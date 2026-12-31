#ifndef HENGEVM_PCIE_H
#define HENGEVM_PCIE_H

#include <stdint.h>

#include "gicv3.h"

/* PCIe host bridge (GPEX compatible): ECAM config space, 32-bit + optional
   64-bit high MMIO windows, legacy INTx (direct or GPEX swizzled), PCIe cap, and MSI-X. */
#define VM_PCI_SLOTS 32
#define VM_PCI_MAX_MSIX 32

struct VmPcie;

typedef struct VmPciMsixEntry {
    uint32_t addr_lo;
    uint32_t addr_hi;
    uint32_t data;
    uint32_t ctrl; /* bit 0: vector mask */
} VmPciMsixEntry;

typedef struct VmPciDev {
    struct VmPcie *bus;
    int slot;
    uint8_t config[4096];
    uint8_t wmask[256];       /* writable bits of the config space (0..255) */
    uint64_t bar_size[6];     /* 0: no BAR; a 64-bit BAR's size sits in its low half */
    uint8_t bar64[6];
    int intx;                 /* current INTA level */
    /* Optional MSI-X state */
    uint8_t msix_cap;         /* config offset of MSI-X cap (0: none) */
    int msix_bar;
    uint16_t msix_nvec;
    uint32_t msix_table_off;
    uint32_t msix_pba_off;
    uint64_t msix_pba;
    VmPciMsixEntry msix_table[VM_PCI_MAX_MSIX];

    void *opaque;
    uint64_t (*bar_read)(struct VmPciDev *d, int bar, uint64_t off, unsigned size);
    void (*bar_write)(struct VmPciDev *d, int bar, uint64_t off, uint64_t v, unsigned size);
    void (*on_config_write)(struct VmPciDev *d);
} VmPciDev;

typedef struct VmPcie {
    VmMachine *m;
    VmGic *gic;
    int intx_base;            /* INTID of INTx line 0 */
    uint64_t msi_doorbell_pa; /* GICv2m MSI_SETSPI_NS PA (e.g. 0x08080040), or 0 */
    VmGicIts *its;            /* GICv3 ITS (GITS_TRANSLATER at its_pa + 0x10040), or NULL */
    uint64_t its_translater_pa;
    int line_count[VM_PCI_SLOTS];
    VmPciDev *dev[VM_PCI_SLOTS];
    VmPciDev bridge;
    uint64_t mmio_base, mmio_size;
    uint64_t high_mmio_base, high_mmio_size;
} VmPcie;

VmPcie *vm_pcie_create(VmMachine *m, VmGic *gic, uint64_t ecam_pa, uint64_t ecam_size, uint64_t mmio_pa,
                       uint64_t mmio_size, int intx_intid);
void vm_pcie_add_high_mmio(VmPcie *p, uint64_t high_pa, uint64_t high_size);
void vm_pcie_add_pio(VmPcie *p, uint64_t pio_pa, uint64_t pio_size);
void vm_pcie_set_msi_doorbell(VmPcie *p, uint64_t doorbell_pa);
void vm_pcie_set_its(VmPcie *p, VmGicIts *its, uint64_t translater_pa);
void vm_pcie_reset(VmPcie *p);

/* Fills in the header; the caller then adds BARs and capabilities. */
void vm_pci_init(VmPciDev *d, uint16_t vendor, uint16_t device, uint32_t class_rev, uint16_t sub_vendor,
                 uint16_t sub_id);
void vm_pci_add_bar(VmPciDev *d, int bar, uint64_t size, int is64);
void vm_pci_add_bar_flags(VmPciDev *d, int bar, uint64_t size, int is64, int prefetch);
void vm_pci_add_pm_cap(VmPciDev *d, uint8_t at);
void vm_pci_add_pcie_cap(VmPciDev *d, uint8_t at);
void vm_pci_add_msix(VmPciDev *d, uint8_t at, int bar, uint32_t table_off, uint32_t pba_off, uint16_t nvec);
int vm_pci_msix_enabled(const VmPciDev *d);
void vm_pci_msix_notify(VmPciDev *d, uint16_t vec);

int vm_pcie_attach(VmPcie *p, VmPciDev *d); /* returns the slot, or -1 */
uint64_t vm_pci_bar_addr(VmPciDev *d, int bar);
int vm_pci_mem_enabled(const VmPciDev *d);
void vm_pci_set_intx(VmPciDev *d, int level);

#endif
