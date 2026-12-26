// Network stub for Android: user-mode networking is not wired yet
#include "net_slirp.h"

uint64_t hv_net_tx_frames = 0;
uint64_t hv_net_rx_frames = 0;

int hv_net_attach(HvMachine *m, HvVirtioNet *n) {
    (void)m;
    (void)n;
    return 0;
}

void hv_net_poll(void) {
}
