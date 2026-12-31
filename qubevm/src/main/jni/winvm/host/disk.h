#ifndef HENGEVM_DISK_H
#define HENGEVM_DISK_H

#include <stdint.h>

// A raw or qcow2 disk image. A raw one may start at an offset
typedef struct HvDisk {
    int fd;
    uint64_t offset;
    uint64_t size;   // bytes visible to the guest
    int readonly;
    struct HvQcow2 *qcow2; // NULL for raw
} HvDisk;

enum { HV_FORMAT_AUTO, HV_FORMAT_RAW, HV_FORMAT_QCOW2 };

int hv_disk_open(HvDisk *d, const char *path, uint64_t offset, int readonly, int format);
void hv_disk_close(HvDisk *d);
// Return 0, or -1 on an I/O error or an access past the end.
int hv_disk_read(HvDisk *d, uint64_t off, void *buf, uint64_t len);
int hv_disk_write(HvDisk *d, uint64_t off, const void *buf, uint64_t len);
int hv_disk_flush(HvDisk *d);
int hv_disk_sync(HvDisk *d);

#endif
