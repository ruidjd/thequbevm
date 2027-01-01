#ifndef HENGEVM_DISK_H
#define HENGEVM_DISK_H

#include <stdint.h>

// a raw or qcow2 or vhd disk image where a raw one may start at an offset
typedef struct VmDisk {
    int fd;
    uint64_t offset;
    uint64_t size;   // bytes visible to the guest
    int readonly;
    struct VmQcow2 *qcow2; // NULL for raw
    struct VmVhd *vhd;     // set for dynamic vhd only
} VmDisk;

enum { VM_FORMAT_AUTO, VM_FORMAT_RAW, VM_FORMAT_QCOW2, VM_FORMAT_VHD };

int vm_disk_open(VmDisk *d, const char *path, uint64_t offset, int readonly, int format);
void vm_disk_close(VmDisk *d);
// Return 0, or -1 on an I/O error or an access past the end.
int vm_disk_read(VmDisk *d, uint64_t off, void *buf, uint64_t len);
int vm_disk_write(VmDisk *d, uint64_t off, const void *buf, uint64_t len);
int vm_disk_flush(VmDisk *d);
int vm_disk_sync(VmDisk *d);

#endif
