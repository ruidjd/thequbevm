// SPDX-License-Identifier, GPL-2.0-or-later
#include "winvirt.h"
#include "virtio_gpu.h"

#include <errno.h>
#include <fcntl.h>
#include <android/log.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include "mmu.h"
#include "timer.h"

// ACPI0013 Generic Event Device (GED) at 0x09080000, read clears latched event bits.
static uint64_t ged_read(void *opaque, uint64_t off, unsigned size) {
    (void)size;
    HvWinVirt *b = opaque;
    if (off == 0) {
        uint32_t ev = __atomic_exchange_n(&b->ged_events, 0, __ATOMIC_ACQ_REL);
        return ev;
    }
    return 0;
}

static void ged_write(void *opaque, uint64_t off, uint64_t v, unsigned size) {
    (void)opaque;
    (void)off;
    (void)v;
    (void)size;
}

static uint64_t tick_locked(HvMachine *m, HvCpu *cpu) {
    HvWinVirt *b = m->tick_opaque;
    uint64_t deadline = hv_timer_update(b->gic, cpu);
    if (cpu->index != 0) return deadline;
    hv_pl031_tick(b->rtc);
    if (b->poll) b->poll();
    hv_xhci_poll(b->usb);
    if (b->hda) hv_hda_poll(b->hda);
    if (b->vblk0) hv_virtio_blk_poll(b->vblk0);
    if (b->vblk1) hv_virtio_blk_poll(b->vblk1);
    return deadline;
}

static uint64_t tick(HvMachine *m, HvCpu *cpu) {
    if (cpu->index != 0) return hv_timer_update(((HvWinVirt *)m->tick_opaque)->gic, cpu);
    hv_dev_lock(m);
    uint64_t deadline = tick_locked(m, cpu);
    hv_dev_unlock(m);
    return deadline;
}

// UART output goes to logcat one line at a time, terminal escape codes are dropped
static char serial_line[512];
static size_t serial_len;
static int serial_state;

static void uart_logcat_cb(void *opaque, uint8_t c) {
    (void)opaque;
    if (serial_state == 1) {
        serial_state = (c == '[') ? 2 : 0;
        return;
    }
    if (serial_state == 2) {
        if (c >= 0x40 && c <= 0x7e) serial_state = 0;
        return;
    }
    if (c == 0x1b) {
        serial_state = 1;
        return;
    }
    if (c == '\r') return;
    if (c == '\n' || serial_len >= sizeof(serial_line) - 1) {
        serial_line[serial_len] = 0;
        if (serial_len) __android_log_print(ANDROID_LOG_INFO, "WinVM-serial", "%s", serial_line);
        serial_len = 0;
        return;
    }
    serial_line[serial_len++] = (char)c;
}

int hv_winvirt_create(HvWinVirt *b, HvMachine *m, HvCpu *cpu, int ncpus, uint64_t ram_size,
                      void *prealloc_ram, const char *code_fd_path, const char *vars_fd_path,
                      HvDisk *disk0, HvDisk *disk1, int disk0_virtio, int disk1_virtio,
                      const uint8_t mac[6], int enable_sound, int enable_virtual_display) {
    memset(b, 0, sizeof *b);
    b->m = m;
    b->cpu = cpu;
    b->ncpus = ncpus < 1 ? 1 : ncpus > HV_MAX_CPUS ? HV_MAX_CPUS : ncpus;
    b->ram_size = ram_size;

    // 1. Allocate guest RAM, a caller buffer, or a private anonymous mapping
    b->ram = prealloc_ram ? (uint8_t *)prealloc_ram : MAP_FAILED;
    if (b->ram == MAP_FAILED)
        b->ram = mmap(NULL, ram_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);

        // 2. Build Flattened Device Tree (placed at 0x40000000 on every reset)
    b->dtb = hv_fdt_build_virt(b->ncpus, WINVIRT_RAM_PA, ram_size, &b->dtb_size);
    if (!b->dtb || b->dtb_size > ram_size) return -1;

        // 3. Flash banks, pflash0 (64 MB read-only UEFI code HvRam) & pflash1 (64 MB persistent CFI01 NVRAM)
    b->flash0 = hv_pflash_create(m, WINVIRT_FLASH0_PA, code_fd_path, 1);
    if (!b->flash0) {
        fprintf(stderr, "winvm: failed to load UEFI firmware %s\n", code_fd_path ? code_fd_path : "(null)");
        return -1;
    }
    b->flash1 = hv_pflash_create(m, WINVIRT_FLASH1_PA, vars_fd_path, 0);
    if (!b->flash1) {
        fprintf(stderr, "winvm: failed to open UEFI NVRAM %s\n", vars_fd_path ? vars_fd_path : "(null)");
        return -1;
    }

        // 4. Register Guest RAM at 0x40000000
    hv_machine_add_ram(m, WINVIRT_RAM_PA, ram_size, b->ram, 0);

        // 5. Interrupt controller, GICv3 + GICv3 ITS (LPI MSI-X for NVMe, xHCI, VirtIO)
    b->gic = hv_gicv3_create(m, WINVIRT_GIC_DIST_PA, WINVIRT_GIC_REDIST_PA);
    b->its = hv_gicv3_its_create(m, b->gic, WINVIRT_GIC_ITS_PA);

        // 6. Platform MMIO peripherals, PL011 UART, PL031 RTC, PL061 GPIO, ACPI GED, fw_cfg + ramfb + ACPI
    b->uart = hv_pl011_create(m, b->gic, WINVIRT_UART_PA, WINVIRT_INTID_UART);
    b->uart->output = uart_logcat_cb;
    b->rtc = hv_pl031_create(m, b->gic, WINVIRT_RTC_PA, WINVIRT_INTID_RTC);
    b->gpio = hv_pl061_create(m, b->gic, WINVIRT_GPIO_PA, WINVIRT_INTID_GPIO);
    hv_machine_add_mmio(m, WINVIRT_GED_PA, 0x1000, b, ged_read, ged_write, "acpi-ged");

    b->fw_cfg = hv_fw_cfg_create(m, WINVIRT_FW_CFG_PA, (uint16_t)ncpus);
    b->fb = hv_fb_display_create(m, b->fw_cfg);
    hv_acpi_build_and_register(b->fw_cfg, b->ncpus, ram_size, 0, 0);

        // 7. PCIe Root Complex (GPEX),
    // Slot 0, Host Bridge (1b36,0008)
    // Slot 1, VirtIO-Net  (1af4,1000)
    // Slot 2, NVMe 0      (1b36,0010, serial QUBEVM0001)
    // Slot 3, xHCI USB 3  (1b36,000d, Port 1 Keyboard + Port 2 Absolute Tablet)
    // Slot 4, NVMe 1      (optional installer/secondary image)
    b->pcie = hv_pcie_create(m, b->gic, WINVIRT_PCIE_ECAM_PA, WINVIRT_PCIE_ECAM_SZ,
                             WINVIRT_PCIE_MMIO_PA, WINVIRT_PCIE_MMIO_SZ, WINVIRT_INTID_PCIE);
    hv_pcie_add_pio(b->pcie, WINVIRT_PCIE_PIO_PA, WINVIRT_PCIE_PIO_SZ);
    hv_pcie_add_high_mmio(b->pcie, WINVIRT_PCIE_HIGH_PA, WINVIRT_PCIE_HIGH_SZ);
    hv_pcie_set_its(b->pcie, b->its, WINVIRT_GIC_TRANSLATER);

    static const uint8_t default_mac[6] = {0x02, 0x57, 0x49, 0x4e, 0x00, 0x01};
    b->net = hv_virtio_net_create(m, b->pcie, mac ? mac : default_mac);
    if (disk0) {
        if (disk0_virtio) b->vblk0 = hv_virtio_blk_create(m, b->pcie, disk0);
        else b->nvme0 = hv_nvme_create(m, b->pcie, disk0, "QUBEVM0001");
    }
    b->usb = hv_xhci_create(m, b->pcie);
    b->hda = hv_hda_create(m, b->pcie);
    if (enable_virtual_display) {
        b->gpu = hv_virtio_gpu_create(m, b->pcie, b->fb);
        if (!b->gpu) return -1;
    }
    if (disk1) {
        if (disk1_virtio) b->vblk1 = hv_virtio_blk_create(m, b->pcie, disk1);
        else b->nvme1 = hv_nvme_create(m, b->pcie, disk1, "QUBEVM0002");
    }
    (void)enable_sound;

    m->tick = tick;
    m->tick_opaque = b;
    return 0;
}

void hv_winvirt_reset_cpu(HvWinVirt *b) {
        // Place fresh DTB at 0x40000000 for EDK2 ArmVirtQemu PrePi entry
    if (b->ram && b->dtb && b->dtb_size <= b->ram_size) {
        memcpy(b->ram, b->dtb, b->dtb_size);
    }
    for (int i = 0; i < b->ncpus; i++) {
        HvCpu *c = &b->cpu[i];
        hv_cpu_reset_index(c, b->m, (uint32_t)i);
        c->mpidr = 0x80000000ULL | (uint32_t)i;
        c->pc = WINVIRT_FLASH0_PA;
        c->x[0] = WINVIRT_RAM_PA; // DTB physical address convention
        c->off = (i != 0);
        c->halted = 0;
    }
}

void hv_winvirt_power_button(HvWinVirt *b) {
    if (!b || !b->gic) return;
    __atomic_fetch_or(&b->ged_events, 0x2U, __ATOMIC_ACQ_REL);
    hv_gicv3_pend(b->gic, WINVIRT_INTID_GED);
}
