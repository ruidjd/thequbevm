// Android JIT region: one executable mapping for translated blocks
#define _GNU_SOURCE
#include "jit_region.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/membarrier.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#ifndef MFD_CLOEXEC
#define MFD_CLOEXEC 0x0001U
#endif

// Split mapping: one read+write view and one read+execute view of the same memfd
static int android_open_split_memfd(HvJitRegion *region, size_t bytes) {
#ifdef __NR_memfd_create
    int fd = (int)syscall(__NR_memfd_create, "winvm-jit", MFD_CLOEXEC);
#else
    int fd = -1;
#endif
    if (fd < 0) return -1;
    if (ftruncate(fd, (off_t)bytes) != 0) {
        close(fd);
        return -1;
    }

    void *rx = mmap(NULL, bytes, PROT_READ | PROT_EXEC, MAP_SHARED, fd, 0);
    if (rx == MAP_FAILED) {
        close(fd);
        return -1;
    }

    void *rw = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (rw == MAP_FAILED) {
        munmap(rx, bytes);
        return -1;
    }

    if (hv_jit_region_attach(region, rx, rw, bytes) != 0) {
        munmap(rw, bytes);
        munmap(rx, bytes);
        return -1;
    }
    region->owned = 1;
    return 0;
}

int hv_jit_region_open(HvJitRegion *region, size_t bytes) {
    memset(region, 0, sizeof(*region));
    syscall(__NR_membarrier, MEMBARRIER_CMD_REGISTER_PRIVATE_EXPEDITED_SYNC_CORE, 0, 0);
    // Android apps get execmem from SELinux, so one read+write+exec mapping works
    void *p = mmap(NULL, bytes, PROT_READ | PROT_WRITE | PROT_EXEC,
                   MAP_PRIVATE | MAP_ANON, -1, 0);
    if (p != MAP_FAILED) {
        region->base = (uint32_t *)p;
        region->capacity = bytes / sizeof(uint32_t);
        region->owned = 1;
        return 0;
    }
    // Fallback for hosts that refuse read+write+exec mappings
    return android_open_split_memfd(region, bytes);
}

int hv_jit_region_attach(HvJitRegion *region, void *rx, void *rw, size_t bytes) {
    memset(region, 0, sizeof(*region));
    if (!rx || !rw || bytes < 4096) return -1;
    region->base = (uint32_t *)rx;
    region->rw_diff = (rx == rw) ? 0 : (intptr_t)((uint8_t *)rw - (uint8_t *)rx);
    region->capacity = bytes / sizeof(uint32_t);
    return 0;
}

void hv_jit_region_close(HvJitRegion *region) {
    if (region->owned && region->base) {
        size_t bytes = region->capacity * sizeof(uint32_t);
        if (region->rw_diff) {
            munmap((uint8_t *)region->base + region->rw_diff, bytes);
        }
        munmap(region->base, bytes);
    }
    memset(region, 0, sizeof(*region));
}

void hv_jit_write(HvJitRegion *region, uint32_t *start, const void *src, size_t bytes) {
    // A branch word can be rewritten while another CPU runs it, so write it atomically
    if (bytes == 4) {
        uint32_t word;
        memcpy(&word, src, 4);
        __atomic_store_n((uint32_t *)((uint8_t *)start + region->rw_diff), word, __ATOMIC_RELEASE);
        return;
    }
    memcpy((uint8_t *)start + region->rw_diff, src, bytes);
}

void hv_jit_finish(HvJitRegion *region, uint32_t *start, size_t words) {
    (void)region;
    char *begin = (char *)start;
    char *end = begin + words * sizeof(uint32_t);
    __builtin___clear_cache(begin, end);
}

int hv_jit_sync_cores(void) {
    return (int)syscall(__NR_membarrier, MEMBARRIER_CMD_PRIVATE_EXPEDITED_SYNC_CORE, 0, 0);
}

uint32_t *hv_jit_reserve(HvJitRegion *region, size_t words) {
    // Keep blocks 8-byte aligned
    words = (words + 1) & ~(size_t)1;
    size_t at = __atomic_fetch_add(&region->used, words, __ATOMIC_RELAXED);
    size_t cap = region->limit && region->limit < region->capacity ? region->limit : region->capacity;
    if (at + words > cap) return NULL;
    return region->base + at;
}

void hv_jit_reset(HvJitRegion *region) {
    region->used = 0;
}
