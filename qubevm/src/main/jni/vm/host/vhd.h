// license gpl see COPYING
// vhd disk images
#ifndef VM_VHD_H
#define VM_VHD_H

#include <stdint.h>

typedef struct VmVhd VmVhd;

enum { VM_VHD_FIXED = 2, VM_VHD_DYNAMIC = 3, VM_VHD_DIFF = 4 };

typedef struct VmVhdFooter {
    uint8_t raw[512];
    uint32_t type;
    uint64_t size;      // bytes visible to the guest
    uint64_t data_off;  // dynamic header position
    uint64_t end;       // first byte past the image data
} VmVhdFooter;

// returns 1 when the file has a valid vhd footer
int vm_vhd_probe(int fd, VmVhdFooter *f);
// dynamic images only and the caller owns fd
VmVhd *vm_vhd_open(int fd, const VmVhdFooter *f, int readonly);
void vm_vhd_close(VmVhd *v);
// return 0 on success and the caller checks the range
int vm_vhd_read(VmVhd *v, uint64_t off, void *buf, uint64_t len);
int vm_vhd_write(VmVhd *v, uint64_t off, const void *buf, uint64_t len);

#endif
