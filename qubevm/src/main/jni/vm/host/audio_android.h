// Android audio hooks for the VM engine
#ifndef HENGEVM_AUDIO_ANDROID_H
#define HENGEVM_AUDIO_ANDROID_H

#include "hda.h"

// Attach the host audio backend to the guest HD Audio controller
void vm_audio_attach_hda(VmHda *hda);
void vm_audio_shutdown(void);

// Guest HD Audio controller, for the host backend to pull samples from
VmHda *vm_audio_get_hda(void);

#endif
