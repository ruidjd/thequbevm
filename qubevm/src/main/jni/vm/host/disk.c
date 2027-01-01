#include "../core/machine.h"
#include "disk.h"
#include "qcow2.h"
#include "vhd.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// fixed images stay raw with the footer cut off
static int open_vhd(VmDisk *d, const char *path, int format) {
    VmVhdFooter f;
    if (!vm_vhd_probe(d->fd, &f)) {
        if (format == VM_FORMAT_VHD) return -1;
        return 0;
    }
    if (f.type == VM_VHD_FIXED && f.size <= f.end) {
        d->size = f.size;
        return 0;
    }
    if (f.type == VM_VHD_DYNAMIC) {
        d->vhd = vm_vhd_open(d->fd, &f, d->readonly);
        if (!d->vhd) return -1;
        d->size = f.size;
        return 0;
    }
    fprintf(stderr, "vhd: %s is differencing or damaged and not supported\n", path);
    return -1;
}

int vm_disk_open(VmDisk *d, const char *path, uint64_t offset, int readonly, int format) {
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
    d->vhd = NULL;
    char magic[8] = {0};
    // vhdx is a different format and reading it as raw can never boot
    if (format == VM_FORMAT_AUTO && !offset && pread(d->fd, magic, 8, 0) == 8 && !memcmp(magic, "vhdxfile", 8)) {
        fprintf(stderr, "disk: %s is vhdx which is not supported\n", path);
        close(d->fd);
        d->fd = -1;
        return -1;
    }
    if (format == VM_FORMAT_QCOW2 || (format == VM_FORMAT_AUTO && !offset && pread(d->fd, magic, 4, 0) == 4 && !memcmp(magic, VM_QCOW2_MAGIC, 4))) {
        d->qcow2 = vm_qcow2_open(d->fd, path, readonly, 0);
        if (!d->qcow2) {
            close(d->fd);
            d->fd = -1;
            return -1;
        }
        d->size = vm_qcow2_size(d->qcow2);
    } else if (!offset && (format == VM_FORMAT_AUTO || format == VM_FORMAT_VHD)) {
        if (open_vhd(d, path, format)) {
            close(d->fd);
            d->fd = -1;
            return -1;
        }
    }
    return 0;
}

void vm_disk_close(VmDisk *d) {
    vm_qcow2_close(d->qcow2);
    d->qcow2 = NULL;
    vm_vhd_close(d->vhd);
    d->vhd = NULL;
    if (d->fd >= 0) close(d->fd);
    d->fd = -1;
}

int vm_disk_read(VmDisk *d, uint64_t off, void *buf, uint64_t len) {
    if (off > d->size || len > d->size - off) return -1;
    if (d->qcow2) return vm_qcow2_read(d->qcow2, off, buf, len);
    if (d->vhd) return vm_vhd_read(d->vhd, off, buf, len);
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

int vm_disk_write(VmDisk *d, uint64_t off, const void *buf, uint64_t len) {
    if (d->readonly || off > d->size || len > d->size - off) return -1;
    if (d->qcow2) return vm_qcow2_write(d->qcow2, off, buf, len);
    if (d->vhd) return vm_vhd_write(d->vhd, off, buf, len);
    // A guest must not turn a raw image into qcow2, its header can name host files
    if (off < 4 && len) {
        uint8_t head[4];
        if (pread(d->fd, head, 4, (off_t)d->offset) != 4) memset(head, 0, 4);
        for (uint64_t i = off; i < 4 && i - off < len; i++) head[i] = ((const uint8_t *)buf)[i - off];
        if (!d->offset && !memcmp(head, VM_QCOW2_MAGIC, 4)) return -1;
    }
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

// VM_FLUSH, 0 fsync the disk, 1 skip the flush, written data stays in the host cache while the host runs
int vm_disk_flush(VmDisk *d) {
    if (d->readonly) return 0;
    if (vm_knob[VM_K_FLUSH] == 1) return 0;
    return fsync(d->fd);
}

int vm_disk_sync(VmDisk *d) {
    if (d->fd < 0 || d->readonly) return 0;
    return fsync(d->fd);
}
