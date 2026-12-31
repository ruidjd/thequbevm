// User-mode NAT backend for virtio-net via libslirp
#define _POSIX_C_SOURCE 200809L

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
static char g_base_dir[512] = "/data/local/tmp";
const char *qube_base_dir = g_base_dir;

void vm_net_set_base_dir(const char *dir) {
    if (!dir || !dir[0]) return;
    size_t len = strlen(dir);
    while (len > 1 && dir[len - 1] == '/') len--;
    if (len >= sizeof(g_base_dir)) len = sizeof(g_base_dir) - 1;
    memcpy(g_base_dir, dir, len);
    g_base_dir[len] = '\0';
}

static char g_hostfwd[1024] = {0};

void vm_net_set_hostfwd(const char *rules) {
    g_hostfwd[0] = '\0';
    if (!rules || !rules[0]) return;
    size_t len = strlen(rules);
    if (len >= sizeof(g_hostfwd)) len = sizeof(g_hostfwd) - 1;
    memcpy(g_hostfwd, rules, len);
    g_hostfwd[len] = '\0';
}

static int parse_addr_port(const char *spec, struct in_addr *addr,
                           const char *default_ip, int *port_out) {
    const char *colon = strrchr(spec, ':');
    if (!colon) return -1;
    size_t ip_len = (size_t)(colon - spec);
    if (ip_len == 0) {
        inet_pton(AF_INET, default_ip, addr);
    } else {
        char ip[64];
        if (ip_len >= sizeof(ip)) return -1;
        memcpy(ip, spec, ip_len);
        ip[ip_len] = '\0';
        if (inet_pton(AF_INET, ip, addr) != 1) return -1;
    }
    char *end = NULL;
    long port = strtol(colon + 1, &end, 10);
    if (end == colon + 1 || *end != '\0' || port < 1 || port > 65535) return -1;
    *port_out = (int)port;
    return 0;
}

static void apply_hostfwd_rules(Slirp *slirp, const char *rules) {
    if (!rules || !rules[0]) return;
    char buf[1024];
    size_t len = strlen(rules);
    if (len >= sizeof(buf)) len = sizeof(buf) - 1;
    memcpy(buf, rules, len);
    buf[len] = '\0';

    char *p = buf;
    while (*p) {
        while (*p == ',' || *p == ';' || *p == ' ' || *p == '\t') p++;
        if (!*p) break;
        char *start = p;
        while (*p && *p != ',' && *p != ';' && *p != ' ' && *p != '\t') p++;
        if (*p) *p++ = '\0';

        if (!strncmp(start, "hostfwd=", 8)) start += 8;
        int is_udp = 0;
        if (!strncmp(start, "tcp:", 4)) {
            is_udp = 0;
            start += 4;
        } else if (!strncmp(start, "udp:", 4)) {
            is_udp = 1;
            start += 4;
        } else {
            fprintf(stderr, "vm-net: ignoring hostfwd rule without tcp:/udp: prefix: %s\n", start);
            continue;
        }

        char *dash = strchr(start, '-');
        if (!dash) {
            fprintf(stderr, "vm-net: invalid hostfwd rule (missing '-'): %s\n", start);
            continue;
        }
        *dash = '\0';
        const char *host_spec = start;
        const char *guest_spec = dash + 1;

        struct in_addr host_addr, guest_addr;
        int host_port = 0, guest_port = 0;
        if (parse_addr_port(host_spec, &host_addr, "0.0.0.0", &host_port) != 0
                || parse_addr_port(guest_spec, &guest_addr, "10.0.2.15", &guest_port) != 0) {
            fprintf(stderr, "vm-net: invalid hostfwd address/port: %s-%s\n", host_spec, guest_spec);
            continue;
        }
        const char *proto = "tcp";
        if (is_udp) {
            proto = "udp";
        }
        if (slirp_add_hostfwd(slirp, is_udp, host_addr, host_port, guest_addr, guest_port) != 0) {
            fprintf(stderr, "vm-net: slirp_add_hostfwd failed for %s:%d -> %d\n",
                    proto, host_port, guest_port);
        } else {
            fprintf(stderr, "vm-net: hostfwd %s:%d -> guest:%d\n",
                    proto, host_port, guest_port);
        }
    }
}

uint64_t vm_net_tx_frames = 0;
uint64_t vm_net_rx_frames = 0;

typedef struct SlirpTimer {
    SlirpTimerId id;
    void *cb_opaque;
    int64_t expire_ms;
    int active;
    int used;
} SlirpTimer;

static Slirp *g_slirp = NULL;
static VmVirtioNet *g_net = NULL;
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
    if (vm_virtio_net_receive(g_net, (const uint8_t *)buf, (uint32_t)len)) {
        vm_net_rx_frames++;
    }
    return (slirp_ssize_t)len;
}

static void guest_error_cb(const char *msg, void *opaque) {
    (void)opaque;
    if (msg) fprintf(stderr, "vm-net: %s\n", msg);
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
    vm_net_tx_frames++;
    slirp_input(g_slirp, frame, (int)len);
}

int vm_net_attach(VmMachine *m, VmVirtioNet *n) {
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
        fprintf(stderr, "vm-net: slirp_new failed\n");
        g_net = NULL;
        return -1;
    }
    apply_hostfwd_rules(g_slirp, g_hostfwd);
    n->opaque = NULL;
    n->transmit = on_guest_tx;
    return 0;
}

void vm_net_poll(void) {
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
