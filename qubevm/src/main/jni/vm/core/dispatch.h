#ifndef HENGEVM_DISPATCH_H
#define HENGEVM_DISPATCH_H

#include "cpu.h"
#include "machine.h"

/* Runs translated code until the CPU halts, the test stop PC is reached, or
   something the dispatcher cannot handle happens. Returns the VM_EXIT_* reason. */
int vm_run(VmCpu *cpu);
/* Runs a single block (after interrupt checks). */
int vm_run_one(VmCpu *cpu);

/* Drops every translated block (the JIT region is reused from the start). */
void vm_flush_blocks(VmMachine *m);

void vm_enter(VmCpu *cpu, void *block);
/* While vm_run runs, the host FPCR/FPSR hold the guest's; these move them in and out. */
void vm_fp_enter(VmCpu *cpu);
void vm_fp_leave(VmCpu *cpu);

void vm_debug_el0_in_kernel(VmCpu *cpu, const char *what);

#endif
