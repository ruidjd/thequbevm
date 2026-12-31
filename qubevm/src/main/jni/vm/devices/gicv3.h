#ifndef HENGEVM_GICV3_H
#define HENGEVM_GICV3_H

#include <pthread.h>
#include <stdint.h>

#include "machine.h"

/* GICv3 with one security state (DS=1), no LPIs or ITS: the distributor, one
   redistributor per CPU, and each CPU's ICC_* system registers. INTIDs 0-15
   are SGIs, 16-31 PPIs (both banked per CPU), 32 and up SPIs. */
#define VM_GIC_NUM_IRQS (256 + 32) /* virt: 256 SPIs */
#define VM_GIC_LPI_BASE 8192
#define VM_GIC_MAX_LPIS 4096

typedef struct VmGicIts VmGicIts;

typedef struct VmGicActive {
    uint16_t intid;
    uint8_t prio, group;
} VmGicActive;

/* One CPU's redistributor (its SGIs, PPIs, and LPIs) and CPU interface. */
typedef struct VmGicCpu {
    uint8_t group[32], grpmod[32], enabled[32], latch[32], level[32], active[32], priority[32], edge[32];
    uint32_t gicr_ctlr;          /* bit 0: EnableLPIs */
    uint32_t waker;
    uint64_t propbaser;          /* GICR_PROPBASER */
    uint64_t pendbaser;          /* GICR_PENDBASER */
    uint64_t lpi_pending[VM_GIC_MAX_LPIS / 64];
    uint64_t pmr, bpr0, bpr1, icc_ctlr, igrpen0, igrpen1, sre;
    uint64_t ap0r, ap1r;         /* active priority bits, one per priority level >> 3 */
    VmGicActive stack[32];       /* acknowledged, not yet priority-dropped */
    int depth;
} VmGicCpu;

typedef struct VmGic {
    VmMachine *m;
    pthread_mutex_t mu;            /* the GIC's own lock (see gicv3.c) */
    uint32_t ctlr;                 /* GICD_CTLR */
    /* SPIs (INTIDs 32 and up; entries below 32 are unused: see VmGicCpu) */
    uint8_t group[VM_GIC_NUM_IRQS];
    uint8_t grpmod[VM_GIC_NUM_IRQS];
    uint8_t enabled[VM_GIC_NUM_IRQS];
    uint8_t latch[VM_GIC_NUM_IRQS];  /* edge or software pending */
    uint8_t level[VM_GIC_NUM_IRQS];  /* input line */
    uint8_t active[VM_GIC_NUM_IRQS];
    uint8_t priority[VM_GIC_NUM_IRQS];
    uint8_t edge[VM_GIC_NUM_IRQS];   /* ICFGR: 1 = edge-triggered */
    uint64_t route[VM_GIC_NUM_IRQS];
    uint64_t spi_on[(VM_GIC_NUM_IRQS + 63) / 64]; /* SPIs that may be enabled (a superset: hppi checks each) */
    VmGicCpu cpu[VM_MAX_CPUS];
} VmGic;

VmGic *vm_gicv3_create(VmMachine *m, uint64_t dist_pa, uint64_t redist_pa);
/* Optional GICv2m MSI frame (64 KB at pa, e.g. 0x08080000 on virt) for MSI/MSI-X without ITS. */
void vm_gicv2m_create(VmMachine *m, VmGic *g, uint64_t pa, int spi_base, int num_spi);
/* GICv3 Interrupt Translation Service (128 KB at pa, e.g. 0x08080000 on virt) for LPI MSI/MSI-X. */
VmGicIts *vm_gicv3_its_create(VmMachine *m, VmGic *g, uint64_t pa);
void vm_gicv3_its_msi(VmGicIts *its, uint32_t devid, uint32_t eventid);
void vm_gicv3_its_reset(VmGicIts *its);
/* Drive an SPI's input line (32+). */
void vm_gicv3_set_irq(VmGic *g, int intid, int level);
/* Drive one CPU's PPI (16-31). */
void vm_gicv3_set_ppi(VmGic *g, int cpu, int intid, int level);
/* Make an SPI pending, as an MSI write does. */
void vm_gicv3_pend(VmGic *g, int intid);
/* Recompute every CPU's IRQ and FIQ inputs (waking any that just got one). */
void vm_gicv3_update(VmGic *g);

#endif
