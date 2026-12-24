// Zero-dependency net_slirp stub for Android libwinvm.so
#include "net_slirp.h"

uint64_t hv_net_tx_frames = 0;
uint64_t hv_net_rx_frames = 0;

void hv_net_set_share_socket(const char *path) { (void)path; }
int hv_net_attach(HvMachine *m, HvVirtioNet *n) { (void)m; (void)n; return 0; }
void hv_net_poll(void) {}
void hv_net_add_hostfwd(int host_port, int guest_port) { (void)host_port; (void)guest_port; }
