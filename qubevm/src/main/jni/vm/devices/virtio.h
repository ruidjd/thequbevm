#ifndef HENGEVM_VIRTIO_H
#define HENGEVM_VIRTIO_H

#include <stdint.h>

#include "pcie.h"

// virtio 1.x over PCI (modern only), split
// virtqueues, INTx or optional MSI-X. Requests are handled synchronously when the
// driver notifies.
#define VM_VIRTQ_MAX 4
#define VM_VIRTQ_MAX_SIZE 1024
#define VM_VIRTQ_MAX_SEGS 128

#define VM_VIRTIO_F_VERSION_1 (1ull << 32)

typedef struct VmVirtq {
    uint16_t size, enabled, last_avail, msix_vector;
    uint64_t desc, avail, used;
    uint8_t out[VM_VIRTQ_MAX_SIZE]; // heads taken and not yet completed (a completion twice corrupts the driver)
} VmVirtq;

typedef struct VmVirtqSeg {
    uint64_t addr;
    uint32_t len;
    int write;     // device writes (driver reads)
} VmVirtqSeg;

typedef struct VmVirtqElem {
    uint16_t head;
    int nseg;
    VmVirtqSeg seg[VM_VIRTQ_MAX_SEGS];
} VmVirtqElem;

typedef struct VmVirtio {
    VmPciDev pci;
    VmMachine *m;
    uint64_t features, driver_features;
    uint32_t dfsel, gfsel;
    uint8_t status, isr, config_gen;
    uint16_t qsel, nq, config_msix_vector;
    VmVirtq q[VM_VIRTQ_MAX];
    uint8_t config[256];
    uint32_t config_len;
    void (*notify)(struct VmVirtio *v, int q);
    void (*config_write)(struct VmVirtio *v, uint32_t off, uint64_t val, unsigned size);
    void (*on_reset)(struct VmVirtio *v);
    void *dev;
} VmVirtio;

// device_id is the virtio device type (1 net, 2 block), PCI IDs default to the
// modern 0x1af4,0x1040+id and may be changed afterwards.
void vm_virtio_init(VmVirtio *v, VmMachine *m, int device_id, uint32_t class_code, int nq, uint64_t features);
void vm_virtio_reset(VmVirtio *v);
void vm_virtio_enable_msix(VmVirtio *v);

// 1 and an element if the driver made one available, 0 if not, -1 if the ring is broken.
int vm_virtq_pop(VmVirtio *v, int q, VmVirtqElem *e);
void vm_virtq_push(VmVirtio *v, int q, const VmVirtqElem *e, uint32_t written);
void vm_virtio_interrupt(VmVirtio *v);
void vm_virtio_queue_interrupt(VmVirtio *v, int q);

// Copy between an element's buffers and host memory, skipping `off` bytes of
// the readable (to) or writable (from) segments. Return bytes copied.
uint32_t vm_virtq_read(VmVirtio *v, const VmVirtqElem *e, uint32_t off, void *buf, uint32_t len);
uint32_t vm_virtq_write(VmVirtio *v, const VmVirtqElem *e, uint32_t off, const void *buf, uint32_t len);
uint32_t vm_virtq_writable(const VmVirtqElem *e);

#endif
