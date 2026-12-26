#ifndef HENGEVM_DISK_H
#define HENGEVM_DISK_H

#include <pthread.h>
#include <stdint.h>

// A disk image file, raw, or qcow2 (v2/v3), optionally starting `offset` bytes in.
typedef struct HvQcow2 HvQcow2;

typedef struct HvDisk {
    int fd;
    uint64_t offset;
    uint64_t size;   // bytes visible to the guest
    int readonly;
    HvQcow2 *qcow2;  // set when the file is a qcow2 image
    pthread_mutex_t mu;
} HvDisk;

int hv_disk_open(HvDisk *d, const char *path, uint64_t offset, int readonly);
void hv_disk_close(HvDisk *d);
// Return 0, or -1 on an I/O error or an access past the end.
int hv_disk_read(HvDisk *d, uint64_t off, void *buf, uint64_t len);
int hv_disk_write(HvDisk *d, uint64_t off, const void *buf, uint64_t len);
int hv_disk_flush(HvDisk *d);
int hv_disk_sync(HvDisk *d);

#endif
