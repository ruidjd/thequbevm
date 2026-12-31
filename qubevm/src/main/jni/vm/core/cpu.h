#ifndef HENGEVM_CPU_H
#define HENGEVM_CPU_H

#include <stddef.h>
#include <stdint.h>

struct VmMachine;

/* One software TLB entry. host = guest VA + addend. The exec tag is the guest
   VA of the 4 KB page. The read and write tags are that minus VM_TLB_ADJ, so
   translated code checks "same page, and the access ends in it" for any access
   of up to 16 bytes with one subtract and shift: VA - tag = offset + 15 must
   be below 4 KB. (An access in a page's last 15 bytes takes the slow path.)
   Invalid tags are VM_TLB_INVALID, which no address minus it brings near 0. */
typedef struct VmTlbEntry {
    uint64_t read_tag;
    uint64_t write_tag;
    uint64_t exec_tag;
    int64_t addend;
} VmTlbEntry;

/* exec_tag is the page's VA and its addend in one word: a block chained across pages checks
   the mapping is what it was with one comparison. Given the addend it gives the VA back. */
static inline uint64_t vm_exec_key(uint64_t page_va, int64_t addend) {
    return page_va ^ ((uint64_t)addend >> 20 | (uint64_t)addend << 44);
}

#define VM_TLB_PAGE_BITS 12
#define VM_TLB_ADJ 15
#define VM_TLB_INVALID 0x8080808080808080ull /* what memset(0x80) leaves */
#define VM_TLB_BITS 14 /* 16384 entries per EL: 64 MB of 4 KB pages */
#define VM_TLB_SIZE (1u << VM_TLB_BITS)
#define VM_IJC_TABLES 16
#define VM_RET_BITS 13 /* entries in a return table */
#define VM_RET_TAB_BYTES ((1u << VM_RET_BITS) * 16)
#define VM_CPU_RET_TAB 0x201000 /* just past the TLB */

/* Guest CPU state. While a translated block runs, host x28 points here and the
   guest's x0..x17, x19..x27, x29 and x30 live in the same host registers.
   Guest x18, x28 and SP stay in this struct: host x18 is free on Android, and the
   translator owns host x28 and the host SP. */
typedef struct VmCpu {
    /* Fixed layout: translated code and host/enter.S address these by offset. */
    uint64_t x[31];          /* 0x000 */
    uint64_t sp;             /* 0x0f8: the guest SP for the current EL and SPSel */
    uint64_t pc;             /* 0x100 */
    uint64_t nzcv;           /* 0x108: N, Z, C, V in bits 31..28 */
    uint64_t exit_routine;   /* 0x110: host address blocks branch to when they leave */
    uint64_t spill[4];       /* 0x118: host scratch registers saved around a rewrite */
    uint32_t exit_reason;    /* 0x138 */
    uint32_t exit_insn;      /* 0x13c */
    __uint128_t v[32];       /* 0x140 */
    uint64_t fpcr;           /* 0x340 */
    uint64_t fpsr;           /* 0x348 */
    uint64_t helper_routine; /* 0x350: vm_helper_entry */
    uint64_t helper_ret;     /* 0x358: where vm_helper_entry returns into the block */
    /* System registers translated code reads and writes directly. */
    uint64_t tpidr_el0;      /* 0x360 */
    uint64_t tpidrro_el0;    /* 0x368 */
    uint64_t tpidr_el1;      /* 0x370 */
    uint64_t elr_el1;        /* 0x378 */
    uint64_t spsr_el1;       /* 0x380 */
    uint64_t sp_el0;         /* 0x388: banked SP_EL0 while SPSel is 1 */
    uint64_t daif;           /* 0x390: D, A, I, F in bits 9..6, as in SPSR */
    uint64_t sp_el1;         /* 0x398: banked SP_EL1 while SPSel is 0 */
    uint64_t pstate_extra;   /* 0x3a0: PAN (bit 22), UAO (23), SSBS (12), DIT (24), TCO (25) */
    uint64_t sctlr_el1;      /* 0x3a8 */
    uint64_t esr_el1;        /* 0x3b0 */
    uint64_t far_el1;        /* 0x3b8 */
    uint32_t exit_req;       /* 0x3c0: set (by another thread too) to make chained blocks leave */
    uint32_t el0_cnt;        /* 0x3c4: CNTKCTL_EL1 bits 1..0 (EL0VCTEN, EL0PCTEN), for translated counter reads */
    uint64_t last_stub;      /* 0x3c8: slot of the unchained exit just taken, or 0 */
    uint64_t ijc;            /* 0x3d0: indirect-branch cache, VM_IJC_TABLES tables of {tag, entry} */
    uint64_t ijc_salt[2];    /* 0x3d8: tags are VA ^ salt, [0] for user (EL0) tables, [1] kernel (see vm_ijc_* in mmu.c) */
    uint64_t miss_site;      /* 0x3e8: --stats: guest PC of the branch whose cache lookup just missed */
    uint64_t excl_addr;      /* 0x3f0: exclusive monitor: guest VA, or ~0 when clear */
    uint32_t excl_size;      /* 0x3f8: bytes the LDXR read */
    uint32_t spsel;          /* 0x3fc: SPSel (translated MSR SPSel writes it) */
    uint64_t excl_val[2];    /* 0x400: what it read (a pair's two halves) */
    uint64_t host_sp;        /* 0x410: the host's stack while blocks run: they keep the guest SP in the SP register */
    uint64_t lines_ptr;      /* 0x418: &pc_state->irq_line (irq, then fiq: one 8-byte load sees both) */
    uint64_t helper_thunk;   /* 0x420: vm_helper_thunk (blocks reach it through a register: it may be out of BL range) */
    uint64_t chain_thunk;    /* 0x428: vm_chain_thunk */
    uint64_t ijc_thunk;      /* 0x430: vm_ijc_thunk */
    uint64_t refill_ret;     /* 0x438: where it goes back to */
    uint64_t ijc_tab[16];    /* 0x440: each flags value's branch-cache table (ijc + flags * table size) */
    uint64_t gaddend[4];     /* 0x4c0: host addends of the pages groups of accesses on one base register were checked in (translate_mem) */
    uint64_t xjump_thunk;    /* 0x4e0: vm_xjump_thunk */
    /* 0x500: what tags in the return tables (ret_tab) are xored with, [0] user, [1] kernel.
       Bits 63..48, as ijc_salt; a new value empties that half of the tables. */
    uint64_t ret_salt[2] __attribute__((aligned(128)));
    uint64_t helper_came_from; /* 0x510: where vm_helper_entry was called from, to tell if it goes back there */
    uint64_t ttbr0_el1;        /* 0x518 */
    uint64_t ttbr1_el1;        /* 0x520 */
    uint64_t vbar_el1;         /* 0x528 */
    uint64_t contextidr_el1;   /* 0x530 */
    uint64_t mdscr_el1;        /* 0x538 */
    /* 0x580: [0] EL0 and unprivileged accesses, [1] EL1, [2] EL1 with PSTATE.PAN set,
       so toggling PAN (the kernel does it around every user copy) flushes nothing.
       [slot][EL0, EL1, EL1 with PAN, unused]: a slot's three in one 128-byte cache line. */
    VmTlbEntry tlb[VM_TLB_SIZE * 4] __attribute__((aligned(128))); /* four tables; where an entry is: vm_tlb_code */
    /* Each flags value's return table: {tag, host address} of the code after a call, by the
       return address's low bits (see put_call). At a multiple of 4 KB from the VmCpu, as the
       translated code adds it with one ADD. */
    char ret_pad[VM_CPU_RET_TAB - 0x580 - (VM_TLB_SIZE * 4 * 32)];
    uint8_t ret_tab[VM_IJC_TABLES][VM_RET_TAB_BYTES];

    /* The rest is only touched by C. */
    struct VmMachine *m;
    uint32_t el;

    /* The exclusive monitor is excl_addr, excl_size and excl_val above: STXR is a
       compare-and-swap against the value the LDXR saw, the way QEMU does it, so
       another CPU's store in between makes it fail. */

    uint64_t tcr_el1;
    uint64_t mair_el1;
    uint64_t amair_el1;
    uint64_t par_el1;
    uint64_t afsr0_el1, afsr1_el1;
    uint64_t cpacr_el1;
    uint64_t csselr_el1;
    uint64_t cntkctl_el1;
    uint64_t actlr_el1;
    uint64_t sctlr_seen;     /* MMU/FP state the current TLB contents were filled under */
    uint64_t asid0_ttbr0;    /* TTBR0 BADDR last bound to ASID 0 (guards ASID-less guests) */
    int asid0_used;          /* whether any user IJC entry filled under ASID 0 */
    uint64_t timer_due;      /* host time this CPU's timer next fires (the dispatcher's last tick said), 0: none */
    /* TLB slots (table << VM_TLB_BITS | index) filled with user addresses since the
       last user flush, so a context switch clears those instead of scanning all
       three tables. More than VM_USER_FILLS means: scan. */
#define VM_USER_FILLS 2048
    uint16_t user_fills[VM_USER_FILLS];
    uint32_t nuser_fills;
#define VM_KERNEL_FILLS 4096
    uint16_t kernel_fills[VM_KERNEL_FILLS];
    uint32_t nkernel_fills;
#define VM_KTTBR_SLOTS 64
    struct { uint64_t ttbr1; uint16_t kgen; } kttbr_map[VM_KTTBR_SLOTS];
    uint32_t kttbr_next, kttbr_count;
    /* Indirect-branch cache salts live in bits 63..48, which no user VA sets and
       every kernel VA has all ones in, so each salt value names a distinct set
       of tags. User salts are per ASID (asid_cid[ASID], 0 = none yet), so a
       process switch keeps every process's entries; dropping one means giving
       its ASID a fresh id. Ids only grow until they run out, then the tables
       are cleared. */
    uint16_t asid_cid[65536];
    uint16_t cid_asid[65536]; /* --stats: the ASID a user id was given to (to tell live tags from dead ones) */
    uint32_t next_cid, kernel_gen;

    /* Generic timer: physical and virtual. The counter is host time scaled to 24 MHz. */
    uint64_t cntv_ctl, cntv_cval;
    uint64_t cntp_ctl, cntp_cval;
    uint64_t cntvoff;

    uint64_t mpidr;
    uint32_t index;          /* which CPU: m->percpu[index] holds its caches and interrupt lines */
    struct VmPerCpu *pc_state;
    uint64_t icount;         /* blocks entered, for tests and stats */
    int halted;              /* SYSTEM_OFF / SYSTEM_RESET / guest panic: the machine stops */
    int off;                 /* PSCI: powered off (a secondary not started yet, or CPU_OFF) until CPU_ON */
    int parked_off;          /* off, and its thread is waiting (so CPU_ON may reset it) */
} VmCpu;

#define VM_CPU_X(n)        ((n) * 8)
#define VM_CPU_SP          0x0f8
#define VM_CPU_PC          0x100
#define VM_CPU_NZCV        0x108
#define VM_CPU_EXIT        0x110
#define VM_CPU_SPILL(n)    (0x118 + (n) * 8)
#define VM_CPU_REASON      0x138
#define VM_CPU_V           0x140
#define VM_CPU_FPCR        0x340
#define VM_CPU_FPSR        0x348
#define VM_CPU_HELPER      0x350
#define VM_CPU_HELPER_RET  0x358
#define VM_CPU_TPIDR_EL0   0x360
#define VM_CPU_TPIDRRO_EL0 0x368
#define VM_CPU_TPIDR_EL1   0x370
#define VM_CPU_ELR_EL1     0x378
#define VM_CPU_SPSR_EL1    0x380
#define VM_CPU_SP_EL0      0x388
#define VM_CPU_DAIF        0x390
#define VM_CPU_PSTATE_EXTRA 0x3a0
#define VM_CPU_SCTLR_EL1   0x3a8
#define VM_CPU_ESR_EL1     0x3b0
#define VM_CPU_FAR_EL1     0x3b8
#define VM_CPU_EXIT_REQ    0x3c0
#define VM_CPU_EL0_CNT     0x3c4
#define VM_CPU_LAST_STUB   0x3c8
#define VM_CPU_IJC         0x3d0
#define VM_CPU_IJC_SALT    0x3d8
#define VM_CPU_MISS_SITE   0x3e8
#define VM_CPU_EXCL_ADDR   0x3f0
#define VM_CPU_EXCL_SIZE   0x3f8
#define VM_CPU_EXCL_VAL    0x400
#define VM_CPU_HOST_SP     0x410
#define VM_CPU_LINES_PTR   0x418
#define VM_CPU_HELPER_THUNK 0x420
#define VM_CPU_CHAIN_THUNK 0x428
#define VM_CPU_IJC_THUNK   0x430
#define VM_CPU_REFILL_RET  0x438
#define VM_CPU_SPSEL       0x3fc
#define VM_CPU_SP_EL1      0x398
#define VM_CPU_IJC_TAB     0x440
#define VM_CPU_TLB         0x580
#define VM_CPU_RET_SALT    0x500
#define VM_CPU_TTBR0_EL1   0x518
#define VM_CPU_TTBR1_EL1   0x520
#define VM_CPU_VBAR_EL1    0x528
#define VM_CPU_CONTEXTIDR_EL1 0x530
#define VM_CPU_MDSCR_EL1   0x538
#define VM_CPU_GADDEND     0x4c0
#define VM_CPU_XJUMP_THUNK 0x4e0

/* Indirect-branch cache: one table per block-flags value, 64K entries of 16 bytes,
   indexed by ((va ^ va >> 16) >> 2) so code at the same offset in different pages spreads out. */
#define VM_IJC_BITS 18
#define VM_UCODE_BITS 18
#define VM_IJC_TABLE_BYTES ((1u << VM_IJC_BITS) * 16)
#define VM_CPU_TLB_EL      32 /* between a slot's tables */

_Static_assert(offsetof(VmCpu, sp) == VM_CPU_SP, "VmCpu layout");
_Static_assert(offsetof(VmCpu, pc) == VM_CPU_PC, "VmCpu layout");
_Static_assert(offsetof(VmCpu, nzcv) == VM_CPU_NZCV, "VmCpu layout");
_Static_assert(offsetof(VmCpu, exit_routine) == VM_CPU_EXIT, "VmCpu layout");
_Static_assert(offsetof(VmCpu, spill) == VM_CPU_SPILL(0), "VmCpu layout");
_Static_assert(offsetof(VmCpu, exit_reason) == VM_CPU_REASON, "VmCpu layout");
_Static_assert(offsetof(VmCpu, v) == VM_CPU_V, "VmCpu layout");
_Static_assert(offsetof(VmCpu, fpcr) == VM_CPU_FPCR, "VmCpu layout");
_Static_assert(offsetof(VmCpu, fpsr) == VM_CPU_FPSR, "VmCpu layout");
_Static_assert(offsetof(VmCpu, helper_routine) == VM_CPU_HELPER, "VmCpu layout");
_Static_assert(offsetof(VmCpu, helper_ret) == VM_CPU_HELPER_RET, "VmCpu layout");
_Static_assert(offsetof(VmCpu, tlb) == VM_CPU_TLB, "VmCpu layout");
_Static_assert(offsetof(VmCpu, ret_salt) == VM_CPU_RET_SALT, "VmCpu layout");
_Static_assert(offsetof(VmCpu, ttbr0_el1) == VM_CPU_TTBR0_EL1, "VmCpu layout");
_Static_assert(offsetof(VmCpu, ttbr1_el1) == VM_CPU_TTBR1_EL1, "VmCpu layout");
_Static_assert(offsetof(VmCpu, vbar_el1) == VM_CPU_VBAR_EL1, "VmCpu layout");
_Static_assert(offsetof(VmCpu, contextidr_el1) == VM_CPU_CONTEXTIDR_EL1, "VmCpu layout");
_Static_assert(offsetof(VmCpu, mdscr_el1) == VM_CPU_MDSCR_EL1, "VmCpu layout");
_Static_assert(offsetof(VmCpu, ret_tab) == VM_CPU_RET_TAB, "VmCpu layout");
_Static_assert(offsetof(VmCpu, gaddend) == VM_CPU_GADDEND, "VmCpu layout");
_Static_assert(offsetof(VmCpu, xjump_thunk) == VM_CPU_XJUMP_THUNK, "VmCpu layout");
_Static_assert(offsetof(VmCpu, tpidr_el0) == VM_CPU_TPIDR_EL0, "VmCpu layout");
_Static_assert(offsetof(VmCpu, daif) == VM_CPU_DAIF, "VmCpu layout");
_Static_assert(offsetof(VmCpu, far_el1) == VM_CPU_FAR_EL1, "VmCpu layout");
_Static_assert(offsetof(VmCpu, exit_req) == VM_CPU_EXIT_REQ, "VmCpu layout");
_Static_assert(offsetof(VmCpu, last_stub) == VM_CPU_LAST_STUB, "VmCpu layout");
_Static_assert(offsetof(VmCpu, ijc_salt) == VM_CPU_IJC_SALT, "VmCpu layout");
_Static_assert(offsetof(VmCpu, excl_addr) == VM_CPU_EXCL_ADDR, "VmCpu layout");
_Static_assert(offsetof(VmCpu, el0_cnt) == VM_CPU_EL0_CNT, "VmCpu layout");
_Static_assert(offsetof(VmCpu, excl_size) == VM_CPU_EXCL_SIZE, "VmCpu layout");
_Static_assert(offsetof(VmCpu, excl_val) == VM_CPU_EXCL_VAL, "VmCpu layout");
_Static_assert(offsetof(VmCpu, host_sp) == VM_CPU_HOST_SP, "VmCpu layout");
_Static_assert(offsetof(VmCpu, lines_ptr) == VM_CPU_LINES_PTR, "VmCpu layout");
_Static_assert(offsetof(VmCpu, helper_thunk) == VM_CPU_HELPER_THUNK, "VmCpu layout");
_Static_assert(offsetof(VmCpu, chain_thunk) == VM_CPU_CHAIN_THUNK, "VmCpu layout");
_Static_assert(offsetof(VmCpu, ijc_thunk) == VM_CPU_IJC_THUNK, "VmCpu layout");
_Static_assert(offsetof(VmCpu, spsel) == VM_CPU_SPSEL, "VmCpu layout");
_Static_assert(offsetof(VmCpu, sp_el1) == VM_CPU_SP_EL1, "VmCpu layout");
_Static_assert(offsetof(VmCpu, ijc_tab) == VM_CPU_IJC_TAB, "VmCpu layout");
_Static_assert(VM_IJC_TABLES == 16, "ijc_tab has one pointer per table");
_Static_assert(sizeof(VmTlbEntry) == 32, "TLB entries are indexed with lsl #5");

/* Why the last block returned to the dispatcher. */
enum {
    VM_EXIT_NONE = 0,
    VM_EXIT_BRANCH,      /* reached the end of a block; pc holds the next guest PC */
    VM_EXIT_SYSREG,      /* a system register write changed state blocks depend on */
    VM_EXIT_EXCEPTION,   /* an exception was taken; pc is the vector */
    VM_EXIT_WFI,
    VM_EXIT_UNDEF,
    VM_EXIT_UNSUPPORTED, /* the translator cannot handle this instruction yet */
    VM_EXIT_HALT,        /* PSCI off, or a test asked to stop */
    VM_EXIT_FLUSH,       /* translated code was invalidated (IC, self-modifying code) */
    VM_EXIT_FAULT_LOOP,  /* fetching the exception vector itself faulted: the guest is dead */
};

/* PSTATE bits as laid out in SPSR. */
#define VM_PSTATE_M_EL1H 0x5u
#define VM_PSTATE_DAIF   (0xfu << 6)
#define VM_PSTATE_I      (1u << 7)
#define VM_PSTATE_F      (1u << 6)
#define VM_PSTATE_PAN    (1u << 22)

/* Which TLB table accesses at this EL use (EL0 for LDTR/STTR). */
static inline int vm_tlb_table(const VmCpu *cpu, int el) {
    return el == 0 ? 0 : (cpu->pstate_extra & VM_PSTATE_PAN) ? 2 : 1;
}

/* Where slot `slot` of TLB table `table` is in cpu->tlb. The old layout keeps a slot's four tables side by side, so a
   lookup's 128-byte cache line holds one useful entry; table-major (VM_TLBT) keeps each table's entries together, so
   the line holds those of four neighbouring pages. Changed only during a stop-the-world flush, which empties every TLB
   (dispatch.c), and translated code is emitted for the layout in force (put_tlb_slot). */
extern int vm_tlb_tmajor;
static inline uint32_t vm_tlb_code(uint32_t slot, int table) {
    return vm_tlb_tmajor ? (uint32_t)table << VM_TLB_BITS | slot : slot << 2 | (uint32_t)table;
}
static inline VmTlbEntry *vm_tlb_ent(VmCpu *cpu, uint32_t slot, int table) { return &cpu->tlb[vm_tlb_code(slot, table)]; }

#endif
