// QGE audio hook replacing host/audio_mac.c
#include "audio_mac.h"

#include <stddef.h>

static HvHda *g_hda;

void hv_audio_attach_hda(HvHda *hda) {
    g_hda = hda;
}

void hv_audio_shutdown(void) {
    g_hda = NULL;
}

void hv_audio_attach(HvVirtioSnd *d) {
    (void)d;
}

// Optional helper for QGE audio backend to pull guest PCM samples (S16LE)
HvHda *hv_audio_get_hda(void) {
    return g_hda;
}
