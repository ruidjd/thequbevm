// User-mode NAT backend for virtio-net via libslirp
#include "net_slirp.h"

#include <arpa/inet.h>
#include <libslirp.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_POLL_FDS 256
#define MAX_TIMERS 8

// Android's libslirp patch reads <qube_base_dir>/etc/resolv.conf
const char *qube_base_dir = "/data/local/tmp";

uint64_t hv_net_tx_frames = 0;
uint64_t hv_net_rx_frames = 0;

typedef struct SlirpTimer {
    SlirpTimerId id;
    void *cb_opaque;
    int64_t expire_ms;
    int active;
    int used;
} SlirpTimer;

static Slirp *g_slirp = NULL;
static HvVirtioNet *g_net = NULL;
static SlirpTimer g_timers[MAX_TIMERS];
static struct pollfd g_fds[MAX_POLL_FDS];
static nfds_t g_nfds = 0;

static int64_t clock_get_ns_cb(void *opaque) {
    (void)opaque;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + (int64_t)ts.tv_nsec;
}

static int64_t now_ms(void) {
    return clock_get_ns_cb(NULL) / 1000000LL;
}

static slirp_ssize_t send_packet_cb(const void *buf, size_t len, void *opaque) {
    (void)opaque;
    if (!g_net) return -1;
    if (hv_virtio_net_receive(g_net, (const uint8_t *)buf, (uint32_t)len)) {
        hv_net_rx_frames++;
    }
    return (slirp_ssize_t)len;
}

static void guest_error_cb(const char *msg, void *opaque) {
    (void)opaque;
    if (msg) fprintf(stderr, "winvm-net: %s\n", msg);
}

static void *timer_new_opaque_cb(SlirpTimerId id, void *cb_opaque, void *opaque) {
    (void)opaque;
    for (int i = 0; i < MAX_TIMERS; i++) {
        if (!g_timers[i].used) {
            g_timers[i].used = 1;
            g_timers[i].active = 0;
            g_timers[i].expire_ms = 0;
            g_timers[i].id = id;
            g_timers[i].cb_opaque = cb_opaque;
            return &g_timers[i];
        }
    }
    return NULL;
}

static void timer_free_cb(void *timer, void *opaque) {
    (void)opaque;
    SlirpTimer *t = (SlirpTimer *)timer;
    if (t) {
        t->used = 0;
        t->active = 0;
    }
}

static void timer_mod_cb(void *timer, int64_t expire_time, void *opaque) {
    (void)opaque;
    SlirpTimer *t = (SlirpTimer *)timer;
    if (t) {
        t->expire_ms = expire_time;
        t->active = 1;
    }
}

static void register_poll_socket_cb(slirp_os_socket fd, void *opaque) {
    (void)fd;
    (void)opaque;
}

static void unregister_poll_socket_cb(slirp_os_socket fd, void *opaque) {
    (void)fd;
    (void)opaque;
}

static void notify_cb(void *opaque) {
    (void)opaque;
}

static const SlirpCb g_slirp_cb = {
    .send_packet = send_packet_cb,
    .guest_error = guest_error_cb,
    .clock_get_ns = clock_get_ns_cb,
    .timer_free = timer_free_cb,
    .timer_mod = timer_mod_cb,
    .notify = notify_cb,
    .timer_new_opaque = timer_new_opaque_cb,
    .register_poll_socket = register_poll_socket_cb,
    .unregister_poll_socket = unregister_poll_socket_cb,
};

static int add_poll_cb(slirp_os_socket fd, int events, void *opaque) {
    (void)opaque;
    if (g_nfds >= MAX_POLL_FDS) return -1;
    short rev = 0;
    if (events & SLIRP_POLL_IN) rev |= POLLIN;
    if (events & SLIRP_POLL_OUT) rev |= POLLOUT;
    if (events & SLIRP_POLL_PRI) rev |= POLLPRI;
    if (events & SLIRP_POLL_ERR) rev |= POLLERR;
    if (events & SLIRP_POLL_HUP) rev |= POLLHUP;
    int idx = (int)g_nfds;
    g_fds[g_nfds].fd = fd;
    g_fds[g_nfds].events = rev;
    g_fds[g_nfds].revents = 0;
    g_nfds++;
    return idx;
}

static int get_revents_cb(int idx, void *opaque) {
    (void)opaque;
    if (idx < 0 || (nfds_t)idx >= g_nfds) return 0;
    short r = g_fds[idx].revents;
    int out = 0;
    if (r & POLLIN) out |= SLIRP_POLL_IN;
    if (r & POLLOUT) out |= SLIRP_POLL_OUT;
    if (r & POLLPRI) out |= SLIRP_POLL_PRI;
    if (r & POLLERR) out |= SLIRP_POLL_ERR;
    if (r & POLLHUP) out |= SLIRP_POLL_HUP;
    return out;
}

static void on_guest_tx(void *opaque, const uint8_t *frame, uint32_t len) {
    (void)opaque;
    if (!g_slirp || !frame || !len) return;
    hv_net_tx_frames++;
    slirp_input(g_slirp, frame, (int)len);
}

int hv_net_attach(HvMachine *m, HvVirtioNet *n) {
    (void)m;
    if (!n) return -1;
    if (g_slirp) {
        slirp_cleanup(g_slirp);
        g_slirp = NULL;
    }
    memset(g_timers, 0, sizeof(g_timers));
    g_net = n;

    SlirpConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.version = 6;
    cfg.in_enabled = true;
    inet_pton(AF_INET, "10.0.2.0", &cfg.vnetwork);
    inet_pton(AF_INET, "255.255.255.0", &cfg.vnetmask);
    inet_pton(AF_INET, "10.0.2.2", &cfg.vhost);
    inet_pton(AF_INET, "10.0.2.15", &cfg.vdhcp_start);
    inet_pton(AF_INET, "10.0.2.3", &cfg.vnameserver);
    cfg.vhostname = "qubevm";
    cfg.disable_host_loopback = false;

    g_slirp = slirp_new(&cfg, &g_slirp_cb, NULL);
    if (!g_slirp) {
        fprintf(stderr, "winvm-net: slirp_new failed\n");
        g_net = NULL;
        return -1;
    }
    n->opaque = NULL;
    n->transmit = on_guest_tx;
    return 0;
}

void hv_net_poll(void) {
    if (!g_slirp) return;

    int64_t now = now_ms();
    for (int i = 0; i < MAX_TIMERS; i++) {
        if (g_timers[i].used && g_timers[i].active && now >= g_timers[i].expire_ms) {
            g_timers[i].active = 0;
            slirp_handle_timer(g_slirp, g_timers[i].id, g_timers[i].cb_opaque);
        }
    }

    uint32_t timeout = 0;
    g_nfds = 0;
    slirp_pollfds_fill_socket(g_slirp, &timeout, add_poll_cb, NULL);

    int select_error = 0;
    if (g_nfds > 0) {
        int r = poll(g_fds, g_nfds, 0);
        if (r < 0) select_error = 1;
    }
    slirp_pollfds_poll(g_slirp, select_error, get_revents_cb, NULL);
}
