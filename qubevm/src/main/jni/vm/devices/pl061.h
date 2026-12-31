#ifndef HENGEVM_PL061_H
#define HENGEVM_PL061_H

#include <stdint.h>

#include "gicv3.h"

/* PL061 GPIO: inputs pulled low unless the host drives
   them; QEMU wires the power button to pin 3. */
typedef struct VmPl061 {
    VmGic *gic;
    int intid;
    uint8_t data, dir, isense, ibe, iev, im, istate, afsel;
    uint8_t input;      /* levels the host drives on input pins */
    uint8_t old_in;
} VmPl061;

VmPl061 *vm_pl061_create(VmMachine *m, VmGic *gic, uint64_t pa, int intid);
void vm_pl061_set_input(VmPl061 *g, int pin, int level);

#endif
