#include "../core/machine.h"
#include "disk.h"
#include "qcow2.h"

#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

int hv_disk_open(HvDisk *d, const char *path, uint64_t offset, int readonly) {
    d->fd = open(path, readonly ? O_RDONLY : O_RDWR);
    if (d->fd < 0) return -1;
    struct stat st;
    if (fstat(d->fd, &st) != 0 || (uint64_t)st.st_size < offset) {
        close(d->fd);
        return -1;
    }
    d->offset = offset;
    d->size = (uint64_t)st.st_size - offset;
    d->readonly = readonly;
    d->qcow2 = NULL;
    pthread_mutex_init(&d->mu, NULL);

    // qcow2 images start with "QFI\xfb"
    uint8_t magic[4];
    if (offset == 0 && pread(d->fd, magic, 4, 0) == 4 && hv_qcow2_magic(magic)) {
        char err[128] = {0};
        d->qcow2 = hv_qcow2_open(d->fd, readonly, path, err, sizeof err);
        if (!d->qcow2) {
            fprintf(stderr, "winvm: cannot open qcow2 disk %s: %s\n", path, err[0] ? err : "bad image");
            pthread_mutex_destroy(&d->mu);
            close(d->fd);
            d->fd = -1;
            return -1;
        }
        d->size = hv_qcow2_size(d->qcow2);
    }
    fprintf(stderr, "disk: %s, %llu sectors, %s%s\n", path, (unsigned long long)(d->size / 512),
            d->qcow2 ? "qcow2" : "raw", readonly ? ", read-only" : "");
    return 0;
}

void hv_disk_close(HvDisk *d) {
    if (d->qcow2) {
        hv_qcow2_close(d->qcow2);
        d->qcow2 = NULL;
    }
    if (d->fd >= 0) close(d->fd);
    d->fd = -1;
    pthread_mutex_destroy(&d->mu);
}

static int disk_read(HvDisk *d, uint64_t off, void *buf, uint64_t len) {
    if (d->qcow2) {
        pthread_mutex_lock(&d->mu);
        int r = hv_qcow2_read(d->qcow2, off, buf, len);
        pthread_mutex_unlock(&d->mu);
        return r;
    }
    if (off > d->size || len > d->size - off) return -1;
    uint8_t *p = buf;
    while (len) {
        ssize_t n = pread(d->fd, p, len, (off_t)(d->offset + off));
        if (n <= 0) return -1;
        p += n;
        off += (uint64_t)n;
        len -= (uint64_t)n;
    }
    return 0;
}

static int disk_write(HvDisk *d, uint64_t off, const void *buf, uint64_t len) {
    if (d->readonly) return -1;
    if (d->qcow2) {
        pthread_mutex_lock(&d->mu);
        int r = hv_qcow2_write(d->qcow2, off, buf, len);
        pthread_mutex_unlock(&d->mu);
        return r;
    }
    if (off > d->size || len > d->size - off) return -1;
    const uint8_t *p = buf;
    while (len) {
        ssize_t n = pwrite(d->fd, p, len, (off_t)(d->offset + off));
        if (n <= 0) return -1;
        p += n;
        off += (uint64_t)n;
        len -= (uint64_t)n;
    }
    return 0;
}

// Request trace for boot diagnosis: every failure, and the first TRACE_LINES
// runs of sequential requests as sector ranges.
#define TRACE_LINES 1500

static void trace(char op, uint64_t off, uint64_t len, int result) {
    static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
    static uint64_t start, end, lines;
    static char run_op;
    pthread_mutex_lock(&mu);
    if (result != 0)
        fprintf(stderr, "disk: %c FAILED sector %llu +%llu\n", op, (unsigned long long)(off / 512),
                (unsigned long long)(len / 512));
    if (lines < TRACE_LINES && (op != run_op || off != end)) {
        if (run_op) {
            fprintf(stderr, "disk: %c %llu +%llu\n", run_op, (unsigned long long)(start / 512),
                    (unsigned long long)((end - start) / 512));
            lines++;
        }
        run_op = op;
        start = off;
    }
    end = off + len;
    // Show the request in hand too: a guest that stops reading never ends its run.
    if (lines < TRACE_LINES && start == off)
        fprintf(stderr, "disk: %c at %llu\n", op, (unsigned long long)(off / 512));
    pthread_mutex_unlock(&mu);
}

int hv_disk_read(HvDisk *d, uint64_t off, void *buf, uint64_t len) {
    int r = disk_read(d, off, buf, len);
    trace('R', off, len, r);
    return r;
}

int hv_disk_write(HvDisk *d, uint64_t off, const void *buf, uint64_t len) {
    int r = disk_write(d, off, buf, len);
    trace('W', off, len, r);
    return r;
}

// HV_FLUSH, 0 fsync the disk, 1 skip the flush, written data stays in the host cache while the host runs
int hv_disk_flush(HvDisk *d) {
    if (d->readonly) return 0;
    if (hv_knob[HV_K_FLUSH] == 1) return 0;
    if (d->qcow2) {
        pthread_mutex_lock(&d->mu);
        int r = hv_qcow2_flush(d->qcow2);
        pthread_mutex_unlock(&d->mu);
        return r;
    }
    return fsync(d->fd);
}

int hv_disk_sync(HvDisk *d) {
    if (d->fd < 0 || d->readonly) return 0;
    if (d->qcow2) {
        pthread_mutex_lock(&d->mu);
        int r = hv_qcow2_flush(d->qcow2);
        pthread_mutex_unlock(&d->mu);
        return r;
    }
    return fsync(d->fd);
}
