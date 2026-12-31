// SPDX-License-Identifier, GPL-2.0-or-later
#ifndef QUBEVM_VIRTIO_GPU_H
#define QUBEVM_VIRTIO_GPU_H

#include "fb_display.h"
#include "virtio.h"

// Single-head, software-rendered 2D display.
VmVirtio *vm_virtio_gpu_create(VmMachine *m, VmPcie *bus, VmFbDisplay *display);

#endif
