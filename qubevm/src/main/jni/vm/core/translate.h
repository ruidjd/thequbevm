#ifndef HENGEVM_TRANSLATE_H
#define HENGEVM_TRANSLATE_H

#include <stdint.h>

#include "machine.h"

/* What a block passes to vm_helper. Lives in the block's literal pool. */
typedef struct VmHelperInfo {
    uint64_t pc;
    uint32_t insn;
    uint32_t op;
} VmHelperInfo;

enum {
    VM_OP_MEM = 1,     /* a load or store the fast path did not handle: emulate it whole */
    VM_OP_MRS,
    VM_OP_MSR,         /* MSR (register) or MSR (immediate); always leaves the block */
    VM_OP_SYS,         /* DC, IC, TLBI, AT */
    VM_OP_EXCEPTION,   /* SVC, HVC, SMC, BRK, HLT */
    VM_OP_ERET,
    VM_OP_UNDEF,
    VM_OP_FPTRAP,      /* FP/SIMD while CPACR_EL1.FPEN traps it */
    VM_OP_CLREX,
    VM_OP_WFI,
    VM_OP_WFE,         /* waits for the exclusive monitor's word to change (or a request); the block carries on */
};

#define VM_MAX_BLOCK_INSNS 128

/* Translates guest code starting at b->va (b->pa, b->flags filled in) into the
   machine's JIT region. `code` is the host copy of the guest instructions and
   `avail` how many may be read before the end of the guest page.
   Returns -1 if the JIT region is full. */
int vm_translate_block(VmMachine *m, VmBlock *b, const uint32_t *code, uint32_t avail);
/* The same in two steps, so CPUs translate in parallel: emit into this
   thread's buffer (no lock needed), then place it in the JIT region (under the
   translation lock). place returns -1 if the region is full. */
int vm_translate_emit(VmMachine *m, VmBlock *b, const uint32_t *code, uint32_t avail);
int vm_translate_place(VmMachine *m, VmBlock *b);
uint32_t vm_translate_last_words(void);

int vm_branch_retarget(uint32_t *w, int64_t off);

#endif
