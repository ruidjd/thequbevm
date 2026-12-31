#ifndef HENGEVM_VIRTIO_NET_H
#define HENGEVM_VIRTIO_NET_H

#include "virtio.h"

/* virtio-net with one queue pair. The host side of the network is a pair of
   hooks: `transmit` gets every frame the guest sends, and frames for the guest
   go in through vm_virtio_net_receive. No backend is attached yet. */
typedef struct VmVirtioNet {
    VmVirtio vio;
    void (*transmit)(void *opaque, const uint8_t *frame, uint32_t len);
    void *opaque;
    uint64_t tx_frames, rx_frames, rx_dropped;
} VmVirtioNet;

VmVirtioNet *vm_virtio_net_create(VmMachine *m, VmPcie *bus, const uint8_t mac[6]);
/* Returns 0 if the guest had no receive buffer posted (the caller keeps the frame for later). */
int vm_virtio_net_receive(VmVirtioNet *n, const uint8_t *frame, uint32_t len);

#endif
