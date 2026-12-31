// SPDX-License-Identifier, GPL-2.0-or-later
#ifndef HV_WINVM_H
#define HV_WINVM_H

#include <stddef.h>
#include <stdint.h>

#include "winvirt.h"

typedef struct HvWinVmConfig {
    const char *code_fd;      // 64 MB EDK2 UEFI firmware (read-only)
    const char *vars_fd;      // 64 MB UEFI NVRAM (read/write persistent)
    HvDriveConfig drives[HV_MAX_DRIVES]; // in command line order
    int ndrives;
    char boot_order[8];       // Boot letters, c is disk and d is CD drive, empty lets firmware decide
    int mouse_relative;       // relative mouse instead of absolute tablet
    int ncpus;
    uint64_t ram_mb;
    size_t jit_bytes;
    void *prealloc_ram;       // Optional pre-allocated guest RAM
    int no_net;
    int enable_sound;
    int enable_virtual_display; // Attach VirtIO GPU, ramfb still stays for UEFI
    int log;
    int stats_interval;
    const char *pc_name;      // smbios product name, null or empty keeps the default
} HvWinVmConfig;

int hv_winvm_create(const HvWinVmConfig *cfg, char *err, size_t errlen);
void hv_winvm_start(int spawn_cpu0, void (*on_exit)(int reason));
int hv_winvm_run_cpu0(void);
void hv_winvm_stop(void);
void hv_winvm_power_button(void);
void hv_winvm_flush_disks(void);

// Display & screenshot hooks (any thread)
void hv_winvm_set_display_layer(void *surface);
void hv_winvm_set_display_frame_limit(unsigned fps);
int hv_winvm_display_size(uint32_t *w, uint32_t *h);
uint64_t hv_winvm_display_frames(void);
int hv_winvm_save_png(const char *path);

// Input hooks (any thread)
void hv_winvm_key_hid(uint8_t usage, int down);
void hv_winvm_key_linux(uint16_t code, int down);
// Normalized tablet pointer, x_norm, y_norm in [0.0, 1.0] mapped to 0..32767,
// buttons, bit0=Left, bit1=Right, bit2=Middle, wheel, -127..127.
void hv_winvm_mouse(int dx, int dy, uint8_t buttons, int8_t wheel);
void hv_winvm_tablet(double x_norm, double y_norm, uint8_t buttons, int8_t wheel);
void hv_winvm_gamepad(const HvGamepadState *state);
void hv_winvm_send_ctrl_alt_del(void);
void hv_winvm_usb_stats(int *kbd_ready, int *tab_ready, uint64_t *delivered);
void hv_winvm_engine_stats(uint64_t *jit_used_bytes, uint64_t *jit_cap_bytes,
                           uint64_t *jit_full_flushes, uint64_t *wfi_ticks);

HvMachine *hv_winvm_machine(void);
HvWinVirt *hv_winvm_board(void);
const char *hv_winvm_reason_name(int reason);

#endif
