#ifndef HENGEVM_MMU_H
#define HENGEVM_MMU_H

#include <stdint.h>
#include <stdio.h>

#include "cpu.h"

struct VmRam;

typedef enum { VM_ACC_READ = 0, VM_ACC_WRITE = 1, VM_ACC_EXEC = 2 } VmAccess;

/* Result of a stage 1 translation for the EL1&0 regime. */
typedef struct VmWalk {
    uint64_t pa;
    uint32_t fsc;        /* 0 on success, otherwise the abort's fault status code */
    int s1ptw;           /* the fault happened reading a table */
    uint64_t block_size; /* size of the mapping that was found */
    uint8_t r, w, x;     /* permissions at the EL that was asked about */
    uint8_t attr;        /* MAIR attribute byte */
} VmWalk;

/* Fault status codes (ESR ISS DFSC/IFSC). */
#define VM_FSC_ADDR_SIZE(l)   (0x00 + (l))
#define VM_FSC_TRANSLATION(l) (0x04 + (l))
#define VM_FSC_ACCESS(l)      (0x08 + (l))
#define VM_FSC_PERMISSION(l)  (0x0c + (l))
#define VM_FSC_EXTERNAL       0x10
#define VM_FSC_ALIGNMENT      0x21

/* el is the EL whose permissions apply (0 for LDTR/STTR at EL1). */
void vm_mmu_walk(VmCpu *cpu, uint64_t va, VmAccess acc, int el, VmWalk *out);

void vm_tlb_flush(VmCpu *cpu);
void vm_tlb_flush_va(VmCpu *cpu, uint64_t va);
void vm_tlb_flush_user(VmCpu *cpu);
void vm_kva_hist_dump(FILE *f); /* VM_KVA_HIST, see mmu.c */
/* A big range of kernel VAs: its kernel entries and cached branch targets, not every process's entries. */
void vm_tlb_flush_kernel_range(VmCpu *cpu, uint64_t va, uint64_t len);
void vm_tlb_flush_user_range(VmCpu *cpu, uint64_t va, uint64_t len);
uint64_t vm_mmu_ukey(const VmCpu *cpu);
void vm_tlb_switch_user(VmCpu *cpu, uint64_t old_ukey, uint64_t new_ukey); /* a process switch */
void vm_tlb_flush_kernel(VmCpu *cpu);
void vm_tlb_stash_drop(VmCpu *cpu, int asid); /* asid -1: all */
/* Empty the indirect-branch cache for all user (0) or for kernel (1) VAs. */
void vm_ijc_reset(VmCpu *cpu, int kernel);
void vm_ijc_switch_kernel(VmCpu *cpu, uint64_t new_ttbr1);
/* The indirect-branch cache slot of a tag (VA ^ salt); translated code computes the same. */
/* The cache is two-way: a tag's set is two entries, this one (way 0, the one
   filled last) and the next. */
static inline uint32_t vm_ijc_index(uint64_t tag) {
    return (uint32_t)(((tag ^ tag >> 16 ^ tag >> 46) >> 2) & ((1u << (VM_IJC_BITS - 1)) - 1)) << 1;
}
static inline uint32_t vm_ijc_key(uint64_t va, uint64_t salt) {
    return (uint32_t)(((va >> VM_TLB_PAGE_BITS) * 0x9e3779b97f4a7c15ull ^ (salt >> 48) * 0xc2b2ae3d27d4eb4full) >> 44);
}
static inline uint32_t vm_large_2m_bit(uint64_t va) {
    return (uint32_t)(((va >> 21) * 0x9e3779b97f4a7c15ull) >> 52); /* 0..4095 */
}
static inline uint32_t vm_large_big_bit(uint64_t va) {
    return (uint32_t)(((va >> 30) * 0x9e3779b97f4a7c15ull) >> 55); /* 0..511 */
}
/* Forget one address space's cached user targets. */
void vm_ijc_drop_asid(VmCpu *cpu, uint16_t asid);
/* TTBR0 changed: use the new address space's user entries. */
void vm_ijc_switch(VmCpu *cpu);
void vm_tlb_flush_va_asid(VmCpu *cpu, uint64_t va, int asid); /* asid -1: every address space */
void vm_ijc_drop_va(VmCpu *cpu, uint64_t va, int asid);
/* Translated code's TLB miss: walk and fill without the full helper (see mmu.c). */
int vm_tlb_refill(VmCpu *cpu, uint64_t va, uint32_t flags);
struct VmBlock;
void vm_ijc_fill(VmCpu *cpu, struct VmBlock *b);
int vm_ijc_fill_checked(VmCpu *cpu, struct VmBlock *b); /* only if the TLB still maps it (0: not cached) */
void *vm_ijc_resolve(VmCpu *cpu, uint64_t va, uint32_t flags);
/* Another CPU's TLBI of one page: drop target's entries for it from here. 1 if
   that is enough (no page walk of target's raced it), 0 if target must do it
   itself and be waited for. Its branch cache is still target's own business. */
/* asid -1: all. 1: done; 0: raced the target's own page walk or cache fill
   (try again); -1: the target has to do it itself. */
int vm_tlbi_drop_remote_va(VmCpu *target, uint64_t va, int asid);       /* just the cached branch targets in the page */
void vm_ijc_drop_range(VmCpu *cpu, uint64_t va, uint64_t len, int asid);
void vm_ucode_add(VmCpu *cpu, uint64_t va); /* a user target was cached in this page (current address space) */
void vm_tlb_protect_code(VmCpu *cpu, const uint8_t *host_page);
void vm_tlb_protect_code_page(VmCpu *cpu, struct VmRam *ram, uint64_t pg); /* the same, through the page's write hints */

/* Translates for a C access of `len` bytes that stays inside one 16 KB page,
   filling the TLB when the page is ordinary RAM. Returns 0 and sets *pa, or the
   fault status code. */
uint32_t vm_mmu_access(VmCpu *cpu, uint64_t va, VmAccess acc, int el, uint64_t *pa);

/* For the dispatcher: host pointer to the guest instructions at va and how many
   can be read before the page ends. On a fault, the instruction abort is taken
   and NULL is returned. */
const uint32_t *vm_mmu_fetch(VmCpu *cpu, uint64_t va, uint64_t *pa, uint32_t *avail);

#endif
