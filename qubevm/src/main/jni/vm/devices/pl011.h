#ifndef HENGEVM_PL011_H
#define HENGEVM_PL011_H

#include <stdint.h>

#include "gicv3.h"

/* PL011 UART. Transmit is immediate, so the TX FIFO always reads empty. */
typedef struct VmPl011 {
    VmGic *gic;
    int intid;
    uint32_t cr, lcr, ibrd, fbrd, ifls, imsc, ris, dmacr;
    uint8_t rx[64];
    int rx_head, rx_count;
    void (*output)(void *opaque, uint8_t c);
    void *output_opaque;
} VmPl011;

VmPl011 *vm_pl011_create(VmMachine *m, VmGic *gic, uint64_t pa, int intid);
/* Host side input; returns 0 if the RX FIFO was full. */
int vm_pl011_receive(VmPl011 *u, uint8_t c);

#endif
