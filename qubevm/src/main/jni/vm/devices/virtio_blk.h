#ifndef HENGEVM_VIRTIO_BLK_H
#define HENGEVM_VIRTIO_BLK_H

#include "disk.h"
#include "virtio.h"

#include <pthread.h>

/* virtio-blk. */

/* Requests run on a worker thread, like a real controller doing DMA, so the
   CPU thread never waits on the host disk. The CPU thread takes requests off
   the virtqueue (notify) and publishes completions and the interrupt
   (vm_virtio_blk_poll, from the board's tick); the worker only touches the
   disk, guest buffers and these indices. */
#define VM_VBLK_RING 256

typedef struct VmVblkReq {
    VmVirtqElem e;
    int q;
    uint32_t written;
    int done;            /* a worker finished it (CPU thread pushes it) */
    int pushed;          /* in the used ring (the slot is free once all before it are too) */
} VmVblkReq;

#define VM_VBLK_WORKERS 4 /* requests in flight at once: the guest queues many, and each waits on the host disk */

typedef struct VmVirtioBlk {
    VmVirtio vio;
    VmDisk *disk;
    uint64_t requests, errors;
    VmVblkReq *ring;
    uint32_t submitted;  /* CPU thread: requests handed to the worker */
    uint32_t completed;  /* workers: requests done (in any order) */
    uint32_t claimed;    /* workers: requests taken (under mu) */
    int inflight;        /* taken, not done */
    int fence;           /* a flush or barrier waits for everything before it: nothing else is taken meanwhile */
    pthread_cond_t done_cv;
    uint32_t published;  /* CPU thread: completions pushed to the used ring */
    pthread_mutex_t mu;
    pthread_cond_t cv;
    pthread_t worker[VM_VBLK_WORKERS];
} VmVirtioBlk;

VmVirtioBlk *vm_virtio_blk_create(VmMachine *m, VmPcie *bus, VmDisk *disk);
/* CPU thread: publish finished requests and raise the interrupt. */
void vm_virtio_blk_poll(VmVirtioBlk *b);
/* Tests: wait for the worker to finish everything submitted, then publish it. */
void vm_virtio_blk_drain(VmVirtioBlk *b);

#endif
