#ifndef HENGEVM_PL031_H
#define HENGEVM_PL031_H

#include <stdint.h>

#include "gicv3.h"

/* PL031 real-time clock: seconds since 1970, from host time plus an offset. */
typedef struct VmPl031 {
    VmGic *gic;
    int intid;
    int64_t offset;   /* guest seconds minus host seconds */
    uint32_t mr, imsc, ris;
} VmPl031;

VmPl031 *vm_pl031_create(VmMachine *m, VmGic *gic, uint64_t pa, int intid);
/* Raises the alarm interrupt when the match time has come. */
void vm_pl031_tick(VmPl031 *r);

#endif
