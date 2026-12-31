#ifndef VM_PFLASH_H
#define VM_PFLASH_H

#include <stdint.h>

#include "machine.h"

#define VM_PFLASH_SIZE (64ull << 20)      /* 64 MB per flash bank on QEMU virt */
#define VM_PFLASH_SECTOR (256u << 10)     /* 256 KB interleaved sector (2 x 128 KB x16 chips) */

typedef struct VmPflash {
    VmMachine *m;
    uint64_t pa;
    uint64_t size;
    uint8_t *data;
    int fd;
    int readonly;
    /* CFI01 state machine */
    int cmd;
    int wcycle;
    uint32_t wcount;
    uint64_t wbase;
    uint8_t status;
    uint8_t cfi[0x60];
} VmPflash;

/* Create a 64 MB flash bank at `pa`.
   If `readonly` is non-zero (e.g. pflash0 UEFI code), maps directly as read-only VmRam
   so the ARM64 JIT executes firmware in place at native speed.
   If `readonly` is 0 (e.g. pflash1 UEFI NVRAM vars), registers CFI01 MMIO and persists
   writes/erases back to `path`. */
VmPflash *vm_pflash_create(VmMachine *m, uint64_t pa, const char *path, int readonly);
void vm_pflash_close(VmPflash *f);

#endif
