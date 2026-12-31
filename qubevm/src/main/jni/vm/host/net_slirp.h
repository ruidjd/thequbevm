#ifndef HENGEVM_NET_SLIRP_H
#define HENGEVM_NET_SLIRP_H

#include "machine.h"
#include "virtio_net.h"

/* User-mode NAT for the guest's virtio-net (see net_slirp.c). Returns 0 on success. */
int vm_net_attach(VmMachine *m, VmVirtioNet *n);
/* CPU thread, from the board's tick: hand frames for the guest to the device. */
void vm_net_poll(void);
/* Set app base directory so libslirp reads <dir>/etc/resolv.conf on Android. */
void vm_net_set_base_dir(const char *dir);
/* Set QEMU-style hostfwd rules (e.g. tcp::2222-:22,udp::5353-:53). */
void vm_net_set_hostfwd(const char *rules);

extern uint64_t vm_net_tx_frames, vm_net_rx_frames;

#endif
