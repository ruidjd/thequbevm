// License GPL, see COPYING
// qcow2 disk images, versions 2 and 3
#ifndef WINVM_QCOW2_H
#define WINVM_QCOW2_H

#include <stdint.h>

typedef struct HvQcow2 HvQcow2;

#define HV_QCOW2_MAGIC "QFI\xfb"

// The caller owns fd. path locates a relative backing file
HvQcow2 *hv_qcow2_open(int fd, const char *path, int readonly, int depth);
void hv_qcow2_close(HvQcow2 *q);
uint64_t hv_qcow2_size(const HvQcow2 *q);
// Return 0 on success, the caller checks the range
int hv_qcow2_read(HvQcow2 *q, uint64_t off, void *buf, uint64_t len);
int hv_qcow2_write(HvQcow2 *q, uint64_t off, const void *buf, uint64_t len);

#endif
