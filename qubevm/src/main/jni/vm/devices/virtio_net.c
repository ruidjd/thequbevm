#include "virtio_net.h"

#include <stdlib.h>
#include <string.h>

#define F_MAC (1ull << 5)
#define F_STATUS (1ull << 16)
#define RXQ 0
#define TXQ 1
#define HDR_LEN 12 /* virtio_net_hdr with num_buffers (VERSION_1) */
#define MAX_FRAME 65550

static void notify(VmVirtio *v, int q) {
    VmVirtioNet *n = v->dev;
    if (q != TXQ) return; /* new receive buffers: nothing waiting to deliver */
    static VmVirtqElem e;
    static uint8_t frame[MAX_FRAME];
    int any = 0;
    while (vm_virtq_pop(v, q, &e) > 0) {
        uint32_t len = vm_virtq_read(v, &e, HDR_LEN, frame, sizeof frame);
        if (n->transmit) n->transmit(n->opaque, frame, len);
        n->tx_frames++;
        vm_virtq_push(v, q, &e, 0);
        any = 1;
    }
    if (any) vm_virtio_interrupt(v);
}

int vm_virtio_net_receive(VmVirtioNet *n, const uint8_t *frame, uint32_t len) {
    VmVirtio *v = &n->vio;
    static VmVirtqElem e;
    if (!(v->status & 4) || !v->q[RXQ].enabled || vm_virtq_pop(v, RXQ, &e) <= 0) return 0;
    if (vm_virtq_writable(&e) < HDR_LEN + len) { /* too small for it: drop the frame, return the buffer */
        vm_virtq_push(v, RXQ, &e, 0);
        vm_virtio_interrupt(v);
        n->rx_dropped++;
        return 1;
    }
    uint8_t hdr[HDR_LEN] = {0};
    hdr[10] = 1; /* num_buffers */
    vm_virtq_write(v, &e, 0, hdr, HDR_LEN);
    vm_virtq_write(v, &e, HDR_LEN, frame, len);
    vm_virtq_push(v, RXQ, &e, HDR_LEN + len);
    vm_virtio_interrupt(v);
    n->rx_frames++;
    return 1;
}

VmVirtioNet *vm_virtio_net_create(VmMachine *m, VmPcie *bus, const uint8_t mac[6]) {
    VmVirtioNet *n = calloc(1, sizeof *n);
    VmVirtio *v = &n->vio;
    vm_virtio_init(v, m, 1, 0x020000, 2, F_MAC | F_STATUS);
    v->pci.config[0x2e] = 0x00; /* SUBSYS_11001AF4: exact primary hardware ID in Red Hat WHQL netkvm.inf */
    v->pci.config[0x2f] = 0x11;
    v->dev = n;
    v->notify = notify;
    memcpy(v->config, mac, 6);
    uint16_t status = 1, pairs = 1; /* link up */
    memcpy(v->config + 6, &status, 2);
    memcpy(v->config + 8, &pairs, 2);
    v->config_len = 12;
    vm_pcie_attach(bus, &v->pci);
    return n;
}
