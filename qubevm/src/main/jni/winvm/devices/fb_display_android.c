// Android/QGE framebuffer bridge replacing devices/fb_metal.m
#include "fb_display.h"

#include <stdint.h>
#include <stdio.h>

void hv_fb_metal_set_layer(HvFbDisplay *fb, void *native_window) {
    if (!fb) return;
    pthread_mutex_lock(&fb->mu);
    fb->metal = native_window;
    pthread_mutex_unlock(&fb->mu);
}

uint64_t hv_fb_metal_frames(HvFbDisplay *fb) {
    if (!fb) return 0;
    pthread_mutex_lock(&fb->mu);
    uint64_t active = fb->active ? 1 : 0;
    pthread_mutex_unlock(&fb->mu);
    return active;
}

int hv_fb_save_png(HvFbDisplay *fb, const char *path) {
    (void)fb;
    (void)path;
    return -1;
}
