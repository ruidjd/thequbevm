#ifndef HENGEVM_SYSREG_H
#define HENGEVM_SYSREG_H

#include <stdint.h>

#include "cpu.h"

/* MRS, MSR (register and immediate), and SYS (DC, IC, TLBI, AT).
   Each returns 1 if the block must leave. */
int vm_sysreg_mrs(VmCpu *cpu, uint32_t insn, uint64_t pc);
int vm_sysreg_msr(VmCpu *cpu, uint32_t insn, uint64_t pc);
int vm_sysreg_sys(VmCpu *cpu, uint32_t insn, uint64_t pc);

// The guest counter (CNTPCT) follows the host monotonic clock at 24 MHz
uint64_t vm_counter(void);

// top speed of the fastest host core in hz or 0 if unknown
uint64_t vm_host_hz(void);

/* One TLBI on one CPU's own TLB and branch cache. */
void vm_tlbi_apply(VmCpu *cpu, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2, uint64_t xt);

#endif
