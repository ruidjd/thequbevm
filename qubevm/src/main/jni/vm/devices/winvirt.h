// SPDX-License-Identifier, GPL-2.0-or-later
#ifndef VM_WINVIRT_H
#define VM_WINVIRT_H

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
#define WINVIRT_FLASH0_PA     0x00000000ULL
#define WINVIRT_FLASH1_PA     0x04000000ULL
#define WINVIRT_GIC_DIST_PA    0x08000000ULL
#define WINVIRT_GIC_ITS_PA     0x08080000ULL
#define WINVIRT_GIC_TRANSLATER 0x08090040ULL
#define WINVIRT_GIC_REDIST_PA  0x080a0000ULL
#define WINVIRT_UART_PA       0x09000000ULL
#define WINVIRT_RTC_PA        0x09010000ULL
#define WINVIRT_FW_CFG_PA     0x09020000ULL
#define WINVIRT_GPIO_PA       0x09030000ULL
#define WINVIRT_GED_PA        0x09080000ULL
#define WINVIRT_PCIE_MMIO_PA  0x10000000ULL
#define WINVIRT_PCIE_MMIO_SZ  0x2eff0000ULL
#define WINVIRT_PCIE_PIO_PA   0x3eff0000ULL
#define WINVIRT_PCIE_PIO_SZ   0x00010000ULL
#define WINVIRT_RAM_PA        0x40000000ULL
#define WINVIRT_PCIE_ECAM_PA  0x4010000000ULL
#define WINVIRT_PCIE_ECAM_SZ  0x10000000ULL
#define WINVIRT_PCIE_HIGH_PA  0x8000000000ULL
#define WINVIRT_PCIE_HIGH_SZ  0x8000000000ULL

#define WINVIRT_INTID_UART    (32 + 1)
#define WINVIRT_INTID_RTC     (32 + 2)
#define WINVIRT_INTID_PCIE    (32 + 3) // SPIs 3..6 -> INTIDs 35..38
#define WINVIRT_INTID_GPIO    (32 + 7)
#define WINVIRT_INTID_GED     (32 + 9) // GSI 41
#define WINVIRT_MSI_BASE      80       // INTIDs 80..143 (64 MSI-X vectors)
#define WINVIRT_MSI_COUNT     64

typedef struct VmWinVirt {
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
} VmWinVirt;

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

int vm_winvirt_create(VmWinVirt *b, VmMachine *m, VmCpu *cpu, int ncpus, uint64_t ram_size, void *prealloc_ram, const char *code_fd_path, const char *vars_fd_path, VmDisk *disks, const VmDriveConfig *drives, int ndrives, const char *boot_order, const uint8_t mac[6], int enable_sound, int enable_virtual_display, const char *pc_name);
void vm_winvirt_reset_cpu(VmWinVirt *b);
void vm_winvirt_power_button(VmWinVirt *b);

#endif
