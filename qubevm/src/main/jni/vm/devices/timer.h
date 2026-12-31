#ifndef HENGEVM_TIMER_H
#define HENGEVM_TIMER_H

#include <stdint.h>

#include "cpu.h"
#include "gicv3.h"

/* The generic timer's outputs: virtual timer on PPI 27,
   physical timer on PPI 30. Level-triggered: asserted while enabled, unmasked
   and expired. */
#define VM_PPI_VTIMER 27
#define VM_PPI_PTIMER 30

/* Updates both lines; returns the counter value of the next expiry, or 0. */
uint64_t vm_timer_update(VmGic *g, VmCpu *cpu);

#endif
