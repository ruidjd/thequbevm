#ifndef VM_NVME_H
#define VM_NVME_H

#include <pthread.h>
#include <stdint.h>

#include "disk.h"
#include "pcie.h"

#define VM_NVME_MAX_QUEUES 17 /* 0: Admin, 1..16: I/O */

typedef struct VmNvmeSq {
    uint64_t pa;
    uint16_t size;  /* number of 64-byte entries */
    uint16_t head;
    uint16_t tail;
    uint16_t cqid;
    int valid;
} VmNvmeSq;

typedef struct VmNvmeCq {
    uint64_t pa;
    uint16_t size;  /* number of 16-byte entries */
    uint16_t head;
    uint16_t tail;
    uint16_t irq_vec;
    uint8_t phase;
    uint8_t ien;
    uint8_t irq_pending;
    int valid;
} VmNvmeCq;

typedef struct VmNvme {
    VmPciDev pci;
    VmMachine *m;
    VmDisk *disk;
    pthread_mutex_t mu;
    char serial[24];

    uint64_t cap;
    uint32_t vs;
    uint32_t intms;
    uint32_t cc;
    uint32_t csts;
    uint32_t aqa;
    uint64_t asq;
    uint64_t acq;

    uint32_t temp_thresh;
    uint32_t arb_feat;
    uint32_t pm_feat;
    uint32_t vwc_feat;
    uint32_t num_queues_feat;

    VmNvmeSq sq[VM_NVME_MAX_QUEUES];
    VmNvmeCq cq[VM_NVME_MAX_QUEUES];

    uint8_t *io_buf;
    uint32_t io_buf_cap;
    uint64_t rd_bytes, wr_bytes;
} VmNvme;

VmNvme *vm_nvme_create(VmMachine *m, VmPcie *bus, VmDisk *disk, const char *serial);

#endif
