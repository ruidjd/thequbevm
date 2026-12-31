#ifndef VM_FB_DISPLAY_H
#define VM_FB_DISPLAY_H

#include <pthread.h>
#include <stdint.h>

#include "fw_cfg.h"
#include "machine.h"
#include "pcie.h"

#define VM_DISPLAY_MAX_WIDTH 2752u
#define VM_DISPLAY_MAX_HEIGHT 2064u
#define VM_DISPLAY_CURSOR_SIZE 64u

// Linear framebuffer display supporting QEMU `ramfb` (etc/ramfb in fw_cfg, used by
// EDK2 ArmVirtQemu GOP -> winload.efi -> Windows 11 BasicDisplay.sys + DWM)
// as well as optional VBE/bochs scanout. Zero MMIO exits per pixel write!

typedef struct VmFbDisplay {
    VmMachine *m;
    pthread_mutex_t mu;

        // Active scanout geometry (protected by mu)
    uint64_t fb_pa;
    const uint8_t *fb_host;
    uint32_t width;
    uint32_t height;
    uint32_t stride;
    uint32_t fourcc; // DRM fourcc, e.g. XR24 / AR24 (32-bit BGRX)
    int active;
    uint8_t *scanout;
    uint32_t scanout_width, scanout_height;
    uint64_t scanout_generation;
    uint8_t cursor[VM_DISPLAY_CURSOR_SIZE * VM_DISPLAY_CURSOR_SIZE * 4];
    uint8_t cursor_background[VM_DISPLAY_CURSOR_SIZE * VM_DISPLAY_CURSOR_SIZE * 4];
    uint32_t cursor_x, cursor_y, cursor_hot_x, cursor_hot_y;
    int cursor_visible;

    // Optional Android host surface handle, the Java presenter copies frames itself
    void *surface;
} VmFbDisplay;

VmFbDisplay *vm_fb_display_create(VmMachine *m, VmFwCfg *fw_cfg);
// Release a successful frame lock with vm_fb_display_unlock_frame.
// Generation is zero for the firmware framebuffer, whose pixels are guest-owned.
int vm_fb_display_lock_frame(VmFbDisplay *fb, const uint8_t **pixels, uint32_t *w, uint32_t *h,
                            uint32_t *stride, uint64_t *generation);
void vm_fb_display_unlock_frame(VmFbDisplay *fb);
int vm_fb_display_set_scanout(VmFbDisplay *fb, uint32_t w, uint32_t h, const uint8_t *pixels, uint32_t stride);
void vm_fb_display_update_scanout(VmFbDisplay *fb, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                                  const uint8_t *pixels, uint32_t stride);
void vm_fb_display_clear_scanout(VmFbDisplay *fb);
void vm_fb_display_set_cursor(VmFbDisplay *fb, uint32_t x, uint32_t y,
                               uint32_t hot_x, uint32_t hot_y, const uint8_t *pixels);
void vm_fb_display_move_cursor(VmFbDisplay *fb, uint32_t x, uint32_t y);

// Android host presentation and screenshot helpers, implemented in fb_display_android.c
void vm_fb_set_surface(VmFbDisplay *fb, void *surface);
uint64_t vm_fb_frames(VmFbDisplay *fb);
int vm_fb_save_png(VmFbDisplay *fb, const char *path);

#endif
