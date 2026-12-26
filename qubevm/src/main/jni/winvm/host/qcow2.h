#ifndef HENGEVM_QCOW2_H
#define HENGEVM_QCOW2_H

#include <stddef.h>
#include <stdint.h>

// qcow2 disk image (v2 and v3), read clusters, write with copy-on-write.
// The caller owns the fd and must keep it open until hv_qcow2_close().
typedef struct HvQcow2 HvQcow2;

int hv_qcow2_magic(const uint8_t *buf);
HvQcow2 *hv_qcow2_open(int fd, int readonly, const char *path, char *err, size_t errlen);
uint64_t hv_qcow2_size(const HvQcow2 *q);
int hv_qcow2_read(HvQcow2 *q, uint64_t off, void *buf, uint64_t len);
int hv_qcow2_write(HvQcow2 *q, uint64_t off, const void *buf, uint64_t len);
int hv_qcow2_flush(HvQcow2 *q);
void hv_qcow2_close(HvQcow2 *q);

#endif
