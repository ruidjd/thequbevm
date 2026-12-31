// SPDX-License-Identifier, GPL-2.0-or-later
#ifndef VM_VIRT_H
#define VM_VIRT_H

#include <stddef.h>
#include <stdint.h>

#include "acpi.h"
#include "disk.h"
#include "fb_display.h"
#include "fdt.h"
#include "fw_cfg.h"
#include "gicv3.h"
#include "machine.h"
#include "nvme.h"
#include "pcie.h"
#include "pflash.h"
#include "pl011.h"
#include "pl031.h"
#include "pl061.h"
#include "hda.h"
#include "virtio_blk.h"
#include "virtio_net.h"
#include "xhci.h"

// Standard ARM64 'virt' physical memory map for EDK2 UEFI + Windows 11 ARM64
#define VIRT_FLASH0_PA     0x00000000ULL
#define VIRT_FLASH1_PA     0x04000000ULL
#define VIRT_GIC_DIST_PA    0x08000000ULL
#define VIRT_GIC_ITS_PA     0x08080000ULL
#define VIRT_GIC_TRANSLATER 0x08090040ULL
#define VIRT_GIC_REDIST_PA  0x080a0000ULL
#define VIRT_UART_PA       0x09000000ULL
#define VIRT_RTC_PA        0x09010000ULL
#define VIRT_FW_CFG_PA     0x09020000ULL
#define VIRT_GPIO_PA       0x09030000ULL
#define VIRT_GED_PA        0x09080000ULL
#define VIRT_PCIE_MMIO_PA  0x10000000ULL
#define VIRT_PCIE_MMIO_SZ  0x2eff0000ULL
#define VIRT_PCIE_PIO_PA   0x3eff0000ULL
#define VIRT_PCIE_PIO_SZ   0x00010000ULL
#define VIRT_RAM_PA        0x40000000ULL
#define VIRT_PCIE_ECAM_PA  0x4010000000ULL
#define VIRT_PCIE_ECAM_SZ  0x10000000ULL
#define VIRT_PCIE_HIGH_PA  0x8000000000ULL
#define VIRT_PCIE_HIGH_SZ  0x8000000000ULL

#define VIRT_INTID_UART    (32 + 1)
#define VIRT_INTID_RTC     (32 + 2)
#define VIRT_INTID_PCIE    (32 + 3) // SPIs 3..6 -> INTIDs 35..38
#define VIRT_INTID_GPIO    (32 + 7)
#define VIRT_INTID_GED     (32 + 9) // GSI 41
#define VIRT_MSI_BASE      80       // INTIDs 80..143 (64 MSI-X vectors)
#define VIRT_MSI_COUNT     64

typedef struct VmVirt {
    VmMachine *m;
    VmCpu *cpu;
    int ncpus;

    uint8_t *ram;
    uint64_t ram_size;
    uint8_t *dtb;
    size_t dtb_size;

    VmPflash *flash0;
    VmPflash *flash1;
    VmGic *gic;
    VmGicIts *its;
    VmPl011 *uart;
    VmPl031 *rtc;
    VmPl061 *gpio;
    VmFwCfg *fw_cfg;
    VmFbDisplay *fb;
    VmVirtio *gpu;
    VmPcie *pcie;
    VmVirtioNet *net;
    VmNvme *nvme0;
    VmNvme *nvme1;
    VmVirtioBlk *vblk0;
    VmVirtioBlk *vblk1;
    VmXhci *usb;
    VmHda *hda;

    uint32_t ged_events;
    void (*poll)(void);
} VmVirt;

#define VM_MAX_DRIVES 6
#define VM_MAX_PCI_DRIVES 2

enum { VM_BUS_NVME, VM_BUS_VIRTIO, VM_BUS_USB };

typedef struct VmDriveConfig {
    const char *file;
    int bus;        // one of the VM_BUS values
    int cdrom;      // USB only
    int readonly;
    int bootindex;  // lower boots first, negative means not set
    int format;     // one of the VM_FORMAT values
} VmDriveConfig;

int vm_virt_create(VmVirt *b, VmMachine *m, VmCpu *cpu, int ncpus, uint64_t ram_size, void *prealloc_ram, const char *code_fd_path, const char *vars_fd_path, VmDisk *disks, const VmDriveConfig *drives, int ndrives, const char *boot_order, const uint8_t mac[6], int enable_sound, int enable_virtual_display, int enable_net, const char *pc_name);
void vm_virt_reset_cpu(VmVirt *b);
void vm_virt_power_button(VmVirt *b);

#endif
