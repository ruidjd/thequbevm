#ifndef HENGEVM_CLASSIFY_H
#define HENGEVM_CLASSIFY_H

#include <stdint.h>

/* What the translator has to do with one A64 instruction. */
typedef enum {
    VM_INSN_COPY,        /* runs unchanged (ALU, SIMD/FP, most hints) */
    VM_INSN_PCREL,       /* ADR, ADRP: guest PC goes into the result */
    VM_INSN_BRANCH,      /* B, BL, B.cond, CBZ/CBNZ, TBZ/TBNZ: direct, target known */
    VM_INSN_BRANCH_REG,  /* BR, BLR, RET and their PAC forms: exit to the dispatcher */
    VM_INSN_ERET,        /* ERET and its PAC forms */
    VM_INSN_LOAD_LITERAL,/* LDR (literal), LDRSW (literal), PRFM (literal) */
    VM_INSN_MEMORY,      /* every other load, store, atomic, or exclusive */
    VM_INSN_PREFETCH,    /* PRFM / PRFUM: dropped */
    VM_INSN_EXCEPTION,   /* SVC, HVC, SMC, BRK, HLT, DCPS */
    VM_INSN_SYSREG,      /* MRS, MSR (register), MSR (immediate) to PSTATE */
    VM_INSN_SYS,         /* SYS/SYSL: DC, IC, TLBI, AT */
    VM_INSN_BARRIER,     /* DSB, DMB, ISB, CLREX, SB */
    VM_INSN_WAIT,        /* WFI, WFE, WFIT, WFET */
    VM_INSN_PAC,         /* PAC*, AUT*, XPAC*, PACGA: strip or no-op */
    VM_INSN_UNDEFINED,
} VmInsnKind;

VmInsnKind vm_classify(uint32_t insn);
const char *vm_insn_kind_name(VmInsnKind kind);

#endif
