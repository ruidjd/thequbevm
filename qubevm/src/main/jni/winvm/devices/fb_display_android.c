// Android framebuffer hooks, the Java side copies the ramfb or VirtIO GPU scanout itself
#include "fb_display.h"

#include <stdint.h>

void hv_fb_set_surface(HvFbDisplay *fb, void *surface) {
    if (!fb) return;
    pthread_mutex_lock(&fb->mu);
    fb->surface = surface;
    pthread_mutex_unlock(&fb->mu);
}

uint64_t hv_fb_frames(HvFbDisplay *fb) {
    if (!fb) return 0;
    pthread_mutex_lock(&fb->mu);
    uint64_t frames = fb->scanout_width ? fb->scanout_generation : (fb->active ? 1 : 0);
    pthread_mutex_unlock(&fb->mu);
    return frames;
}

int hv_fb_save_png(HvFbDisplay *fb, const char *path) {
    (void)fb;
    (void)path;
    return -1;
}
