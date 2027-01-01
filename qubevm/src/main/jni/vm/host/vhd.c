// license gpl see COPYING
// the layout follows the microsoft vhd spec and all numbers on disk are big endian
// a fixed image is raw data plus a footer so disk.c reads it directly
#include "vhd.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define UNUSED_BLOCK 0xffffffffu
#define MAX_BLOCK (256u << 20)
#define MAX_BAT_BYTES (32u << 20)

struct VmVhd {
    int fd, readonly;
    pthread_mutex_t mu;
    uint64_t bat_off;
    uint64_t end;          // where the next block goes
    uint32_t block;        // data bytes per block
    uint32_t bitmap;       // sector bitmap bytes in front of each block
    uint32_t entries, *bat; // in host byte order
    uint8_t footer[512];
};

static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint64_t get64(const uint8_t *p) { return (uint64_t)get32(p) << 32 | get32(p + 4); }
static void put32(uint8_t *p, uint32_t v) { p[0] = v >> 24, p[1] = v >> 16, p[2] = v >> 8, p[3] = (uint8_t)v; }

// bytes past the end of the file read as zero
static int read_at(int fd, void *buf, uint64_t len, uint64_t off) {
    uint8_t *p = buf;
    while (len) {
        ssize_t n = pread(fd, p, len, (off_t)off);
        if (n < 0) return -1;
        if (n == 0) {
            memset(p, 0, len);
            return 0;
        }
        p += n, off += (uint64_t)n, len -= (uint64_t)n;
    }
    return 0;
}

static int write_at(int fd, const void *buf, uint64_t len, uint64_t off) {
    const uint8_t *p = buf;
    while (len) {
        ssize_t n = pwrite(fd, p, len, (off_t)off);
        if (n <= 0) return -1;
        p += n, off += (uint64_t)n, len -= (uint64_t)n;
    }
    return 0;
}

// ones complement of the byte sum with the checksum field left out
static int checksum_ok(const uint8_t *p, unsigned len, unsigned at) {
    uint32_t sum = 0;
    for (unsigned i = 0; i < len; i++)
        if (i < at || i >= at + 4) sum += p[i];
    return get32(p + at) == ~sum;
}

static int footer_at(int fd, uint64_t off, unsigned len, uint8_t *raw) {
    memset(raw, 0, 512);
    if (pread(fd, raw, len, (off_t)off) != (ssize_t)len) return 0;
    return !memcmp(raw, "conectix", 8) && checksum_ok(raw, 512, 64);
}

int vm_vhd_probe(int fd, VmVhdFooter *f) {
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < 512) return 0;
    uint64_t size = (uint64_t)st.st_size;
    if (footer_at(fd, size - 512, 512, f->raw)) {
        f->end = size - 512;
    } else if (footer_at(fd, size - 511, 511, f->raw)) {
        f->end = size - 511; // old virtual pc footers are one byte short
    } else {
        // dynamic images keep a copy at the start in case the tail is damaged
        if (!footer_at(fd, 0, 512, f->raw) || get32(f->raw + 60) == VM_VHD_FIXED) return 0;
        f->end = size;
    }
    f->data_off = get64(f->raw + 16);
    f->size = get64(f->raw + 48);
    f->type = get32(f->raw + 60);
    return 1;
}

VmVhd *vm_vhd_open(int fd, const VmVhdFooter *f, int readonly) {
    uint8_t h[1024];
    struct stat st;
    if (fstat(fd, &st) != 0 || read_at(fd, h, sizeof h, f->data_off) || memcmp(h, "cxsparse", 8) || !checksum_ok(h, sizeof h, 36)) {
        fprintf(stderr, "vhd: bad dynamic header\n");
        return NULL;
    }
    uint64_t bat_off = get64(h + 16);
    uint32_t entries = get32(h + 28), block = get32(h + 32);
    if (block < 512 || block > MAX_BLOCK || (block & (block - 1))) {
        fprintf(stderr, "vhd: bad block size %u\n", block);
        return NULL;
    }
    if (!f->size || f->size > (uint64_t)entries * block) {
        fprintf(stderr, "vhd: bad disk size\n");
        return NULL;
    }
    uint64_t need = (f->size + block - 1) / block;
    if (need * 4 > MAX_BAT_BYTES || bat_off > (uint64_t)st.st_size || need * 4 > (uint64_t)st.st_size - bat_off) {
        fprintf(stderr, "vhd: bad block table\n");
        return NULL;
    }
    VmVhd *v = calloc(1, sizeof *v);
    if (!v) return NULL;
    v->bat = malloc(need * 4);
    if (!v->bat || read_at(fd, v->bat, need * 4, bat_off)) {
        free(v->bat);
        free(v);
        return NULL;
    }
    v->fd = fd;
    v->readonly = readonly;
    v->bat_off = bat_off;
    v->block = block;
    v->bitmap = ((block / 512 + 7) / 8 + 511) & ~511u;
    v->entries = (uint32_t)need;
    v->end = f->end;
    memcpy(v->footer, f->raw, 512);
    for (uint32_t i = 0; i < v->entries; i++) {
        v->bat[i] = get32((uint8_t *)&v->bat[i]);
        if (v->bat[i] == UNUSED_BLOCK) continue;
        // never place a new block over an existing one
        uint64_t past = (uint64_t)v->bat[i] * 512 + v->bitmap + v->block;
        if (past > v->end) v->end = past;
    }
    v->end = (v->end + 511) & ~511ull;
    pthread_mutex_init(&v->mu, NULL);
    return v;
}

void vm_vhd_close(VmVhd *v) {
    if (!v) return;
    pthread_mutex_destroy(&v->mu);
    free(v->bat);
    free(v);
}

static int alloc_block(VmVhd *v, uint64_t i) {
    uint64_t start = v->end, next = start + v->bitmap + v->block;
    if (start / 512 >= UNUSED_BLOCK) return -1;
    // the footer moves first so the file always ends with one
    if (write_at(v->fd, v->footer, 512, next)) return -1;
    v->end = next;
    // the bitmap overwrites the old footer and the data after it reads as zero
    uint8_t *map = malloc(v->bitmap);
    if (!map) return -1;
    memset(map, 0xff, v->bitmap);
    int rc = write_at(v->fd, map, v->bitmap, start);
    free(map);
    if (rc) return -1;
    uint8_t be[4];
    put32(be, (uint32_t)(start / 512));
    if (write_at(v->fd, be, 4, v->bat_off + 4 * i)) return -1;
    v->bat[i] = (uint32_t)(start / 512);
    return 0;
}

// set the bitmap bits of sectors first to last in the block at start
static int mark_sectors(VmVhd *v, uint64_t start, uint64_t first, uint64_t last) {
    uint8_t map[64];
    uint64_t s = first;
    while (s <= last) {
        uint64_t at = s / 8, n = last / 8 - at + 1;
        if (n > sizeof map) n = sizeof map;
        if (read_at(v->fd, map, n, start + at)) return -1;
        int dirty = 0;
        for (; s <= last && s / 8 < at + n; s++) {
            uint8_t bit = (uint8_t)(0x80 >> (s % 8));
            if (map[s / 8 - at] & bit) continue;
            map[s / 8 - at] |= bit;
            dirty = 1;
        }
        if (dirty && write_at(v->fd, map, n, start + at)) return -1;
    }
    return 0;
}

static int vhd_io(VmVhd *v, uint64_t off, uint8_t *buf, uint64_t len, int write) {
    int rc = 0;
    pthread_mutex_lock(&v->mu);
    while (len && !rc) {
        uint64_t i = off / v->block, in = off % v->block, n = v->block - in;
        if (n > len) n = len;
        if (write && v->bat[i] == UNUSED_BLOCK) rc = alloc_block(v, i);
        if (rc) break;
        if (v->bat[i] == UNUSED_BLOCK) {
            memset(buf, 0, n);
        } else {
            uint64_t start = (uint64_t)v->bat[i] * 512, data = start + v->bitmap + in;
            if (write) {
                rc = write_at(v->fd, buf, n, data);
                if (!rc) rc = mark_sectors(v, start, in / 512, (in + n - 1) / 512);
            } else {
                rc = read_at(v->fd, buf, n, data);
            }
        }
        off += n, buf += n, len -= n;
    }
    pthread_mutex_unlock(&v->mu);
    return rc;
}

int vm_vhd_read(VmVhd *v, uint64_t off, void *buf, uint64_t len) { return vhd_io(v, off, buf, len, 0); }

int vm_vhd_write(VmVhd *v, uint64_t off, const void *buf, uint64_t len) {
    if (v->readonly) return -1;
    return vhd_io(v, off, (uint8_t *)(uintptr_t)buf, len, 1);
}
