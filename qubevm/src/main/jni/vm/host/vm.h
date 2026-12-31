// SPDX-License-Identifier, GPL-2.0-or-later
#ifndef VM_VM_H
#define VM_VM_H

#include <stddef.h>
#include <stdint.h>

#include "virt.h"

typedef struct VmVmConfig {
    const char *code_fd;      // 64 MB EDK2 UEFI firmware (read-only)
    const char *vars_fd;      // 64 MB UEFI NVRAM (read/write persistent)
    VmDriveConfig drives[VM_MAX_DRIVES]; // in command line order
    int ndrives;
    char boot_order[8];       // Boot letters, c is disk and d is CD drive, empty lets firmware decide
    int mouse_relative;       // relative mouse instead of absolute tablet
    int ncpus;
    uint64_t ram_mb;
    size_t jit_bytes;
    void *prealloc_ram;       // Optional pre-allocated guest RAM
    int no_net;
    const char *hostfwd;      // optional user-mode hostfwd rules
    int enable_sound;
    int enable_virtual_display; // Attach VirtIO GPU, ramfb still stays for UEFI
    int log;
    int stats_interval;
    const char *machine_type; // board type, virt or vmapple
    const char *pc_name;      // smbios product name, null or empty keeps the default
} VmVmConfig;

int vm_vm_create(const VmVmConfig *cfg, char *err, size_t errlen);
void vm_vm_start(int spawn_cpu0, void (*on_exit)(int reason));
int vm_vm_run_cpu0(void);
void vm_vm_stop(void);
void vm_vm_power_button(void);
void vm_vm_flush_disks(void);

// Display & screenshot hooks (any thread)
void vm_vm_set_display_layer(void *surface);
void vm_vm_set_display_frame_limit(unsigned fps);
int vm_vm_display_size(uint32_t *w, uint32_t *h);
uint64_t vm_vm_display_frames(void);
int vm_vm_save_png(const char *path);

// Input hooks (any thread)
void vm_vm_key_hid(uint8_t usage, int down);
void vm_vm_key_linux(uint16_t code, int down);
// Normalized tablet pointer, x_norm, y_norm in [0.0, 1.0] mapped to 0..32767,
// buttons, bit0=Left, bit1=Right, bit2=Middle, wheel, -127..127.
void vm_vm_mouse(int dx, int dy, uint8_t buttons, int8_t wheel);
void vm_vm_tablet(double x_norm, double y_norm, uint8_t buttons, int8_t wheel);
void vm_vm_usb_stats(int *kbd_ready, int *tab_ready, uint64_t *delivered);
void vm_vm_engine_stats(uint64_t *jit_used_bytes, uint64_t *jit_cap_bytes,
                           uint64_t *jit_full_flushes, uint64_t *wfi_ticks);

VmMachine *vm_vm_machine(void);
VmVirt *vm_vm_board(void);
const char *vm_vm_reason_name(int reason);

#endif
