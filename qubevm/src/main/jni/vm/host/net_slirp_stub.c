// Network stub for Android: user-mode networking is not wired yet
#include "net_slirp.h"

uint64_t vm_net_tx_frames = 0;
uint64_t vm_net_rx_frames = 0;

int vm_net_attach(VmMachine *m, VmVirtioNet *n) {
    (void)m;
    (void)n;
    return 0;
}

void vm_net_poll(void) {
}

void vm_net_set_base_dir(const char *dir) {
    (void)dir;
}

void vm_net_set_hostfwd(const char *rules) {
    (void)rules;
}
