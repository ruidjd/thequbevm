#ifndef HENGEVM_EXCEPTION_H
#define HENGEVM_EXCEPTION_H

#include <stdint.h>

#include "cpu.h"

/* Exception classes (ESR_ELx.EC). */
#define VM_EC_UNKNOWN     0x00
#define VM_EC_FP_ACCESS   0x07
#define VM_EC_ILLEGAL     0x0e
#define VM_EC_SVC64       0x15
#define VM_EC_HVC64       0x16
#define VM_EC_SMC64       0x17
#define VM_EC_SYSREG      0x18
#define VM_EC_IABT_LOWER  0x20
#define VM_EC_IABT_SAME   0x21
#define VM_EC_PC_ALIGN    0x22
#define VM_EC_DABT_LOWER  0x24
#define VM_EC_DABT_SAME   0x25
#define VM_EC_SP_ALIGN    0x26
#define VM_EC_BRK         0x3c

enum { VM_EXC_SYNC = 0, VM_EXC_IRQ = 1, VM_EXC_FIQ = 2, VM_EXC_SERROR = 3 };

/* PSTATE in SPSR layout, and setting it back (switches EL and SP bank). */
uint64_t vm_pstate_get(VmCpu *cpu);
void vm_pstate_set(VmCpu *cpu, uint64_t spsr);
/* Bank the current SP and select SP_EL0 or SP_ELx for (el, spsel). */
void vm_sp_switch(VmCpu *cpu, uint32_t el, uint32_t spsel);

/* Takes an exception to EL1. ret is the preferred return address (ELR_EL1). */
void vm_take_exception(VmCpu *cpu, int type, uint32_t esr, uint64_t far, int set_far, uint64_t ret);
void vm_raise_sync(VmCpu *cpu, uint32_t ec, uint32_t iss, uint64_t far, uint64_t pc);
void vm_raise_undef(VmCpu *cpu, uint64_t pc);
void vm_raise_abort(VmCpu *cpu, int insn, uint64_t va, uint32_t fsc, int wnr, int s1ptw, uint64_t pc);
void vm_eret(VmCpu *cpu);

/* SVC, HVC and SMC (PSCI), BRK, HLT at pc. Returns 0 to carry on after a
   firmware call, 1 to leave the block. */
int vm_exception_insn(VmCpu *cpu, uint32_t insn, uint64_t pc);

/* Prints x0-x3 and the strings they point to (bring-up aid). */
void vm_debug_args(VmCpu *cpu);

/* Called by the dispatcher between blocks. Returns 1 if an interrupt was taken. */
int vm_check_interrupts(VmCpu *cpu);

#endif
