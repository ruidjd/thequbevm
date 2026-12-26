// Android audio hooks for the WinVM engine
#ifndef HENGEVM_AUDIO_ANDROID_H
#define HENGEVM_AUDIO_ANDROID_H

#include "hda.h"

// Attach the host audio backend to the guest HD Audio controller
void hv_audio_attach_hda(HvHda *hda);
void hv_audio_shutdown(void);

// Guest HD Audio controller, for the host backend to pull samples from
HvHda *hv_audio_get_hda(void);

#endif
