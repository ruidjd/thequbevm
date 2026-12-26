#ifndef HENGEVM_STALL_H
#define HENGEVM_STALL_H

#include "machine.h"

/* Call on CPU 0 after a kick. If no interrupt was taken for 10 seconds, logs
   where the guest is: registers, code, and the module and offset of pc and lr. */
void hv_stall_check(HvCpu *cpu);

/* Boot diagnosis: call on each newly translated block. Logs blocks that build
   the status of a missing file or device, with the call chain. */
void hv_status_probe(HvCpu *cpu, uint64_t va, const uint32_t *code, uint32_t n);

#endif
