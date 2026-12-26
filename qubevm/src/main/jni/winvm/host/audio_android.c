// Android audio backend for the WinVM engine
// The guest sees the HD Audio controller, playback is not wired yet
#include "audio_android.h"

#include <stddef.h>

static HvHda *g_hda;

void hv_audio_attach_hda(HvHda *hda) {
    g_hda = hda;
}

void hv_audio_shutdown(void) {
    g_hda = NULL;
}

// The host backend pulls guest PCM samples (S16LE) through this pointer
HvHda *hv_audio_get_hda(void) {
    return g_hda;
}
