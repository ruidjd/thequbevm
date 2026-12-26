#ifndef HENGEVM_DISPATCH_H
#define HENGEVM_DISPATCH_H

#include "cpu.h"
#include "machine.h"

/* Runs translated code until the CPU halts, the test stop PC is reached, or
   something the dispatcher cannot handle happens. Returns the HV_EXIT_* reason. */
int hv_run(HvCpu *cpu);
/* Runs a single block (after interrupt checks). */
int hv_run_one(HvCpu *cpu);

/* Drops every translated block (the JIT region is reused from the start). */
void hv_flush_blocks(HvMachine *m);

void hv_enter(HvCpu *cpu, void *block);
/* While hv_run runs, the host FPCR/FPSR hold the guest's; these move them in and out. */
void hv_fp_enter(HvCpu *cpu);
void hv_fp_leave(HvCpu *cpu);

void hv_debug_el0_in_kernel(HvCpu *cpu, const char *what);

// Recent helper calls per CPU, kept for the synchronous-exception dump
typedef struct HvTrace {
    uint64_t pc, x16, x17, x7, x15, x30, s0, s1, s2;
    uint32_t insn, op;
} HvTrace;
#define HV_TRACE_N 32
extern HvTrace hv_htrace[2][HV_TRACE_N];
extern uint32_t hv_htrace_n[2];

#endif
