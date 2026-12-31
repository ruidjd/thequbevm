// License GPL, see COPYING
// qcow2 disk images, versions 2 and 3
#ifndef VM_QCOW2_H
#define VM_QCOW2_H

#include <stdint.h>

typedef struct VmQcow2 VmQcow2;

#define VM_QCOW2_MAGIC "QFI\xfb"

// The caller owns fd. path locates a relative backing file
VmQcow2 *vm_qcow2_open(int fd, const char *path, int readonly, int depth);
void vm_qcow2_close(VmQcow2 *q);
uint64_t vm_qcow2_size(const VmQcow2 *q);
// Return 0 on success, the caller checks the range
int vm_qcow2_read(VmQcow2 *q, uint64_t off, void *buf, uint64_t len);
int vm_qcow2_write(VmQcow2 *q, uint64_t off, const void *buf, uint64_t len);

#endif
