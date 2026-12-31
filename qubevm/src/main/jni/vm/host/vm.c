// SPDX-License-Identifier, GPL-2.0-or-later
#include "vm.h"

#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ucontext.h>
#include <time.h>
#include <unistd.h>

#include "audio_android.h"
#include "dispatch.h"
#include "net_slirp.h"

static VmMachine m;
static VmCpu cpus[VM_MAX_CPUS];
static pthread_t sec_threads[VM_MAX_CPUS];
static int ncpus = 1;
static VmVirt board;
static VmDisk disks[VM_MAX_DRIVES];
static int ndisks;
static int net_on;
static _Atomic int stop_requested;

static pthread_mutex_t display_lock = PTHREAD_MUTEX_INITIALIZER;
static void *display_layer;
static int display_layer_set;
static _Atomic(VmFbDisplay *) display_fb;

static void (*exit_cb)(int reason);

VmMachine *vm_vm_machine(void) { return &m; }
VmVirt *vm_vm_board(void) { return &board; }

const char *vm_vm_reason_name(int r) {
    switch (r) {
    case VM_EXIT_HALT: return "halt";
    case VM_EXIT_WFI: return "wfi with nothing to wake it";
    case VM_EXIT_UNSUPPORTED: return "unsupported instruction";
    case VM_EXIT_FAULT_LOOP: return "fault loop on exception vector";
    default: return "other";
    }
}

static void board_poll(void) {
    if (net_on) vm_net_poll();
}

static int fail(char *err, size_t n, const char *msg) {
    if (err && n) snprintf(err, n, "%s", msg);
    return -1;
}

static struct sigaction prior_ill, prior_bus, prior_segv;
static void on_ill(int sig, siginfo_t *info, void *ctx) {
    ucontext_t *uc = ctx;
    // bionic keeps the faulting pc in the flat arm64 sigcontext
    uint64_t pc = (uint64_t)uc->uc_mcontext.pc;
    uint64_t rx = (uint64_t)(uintptr_t)m.jit.base;
    uint64_t size = (uint64_t)m.jit.capacity * 4;
    int in_rx = pc >= rx && pc < rx + size;
    if (sig == SIGILL || in_rx) {
        fprintf(stderr, "vm: signal %d in JIT: host_pc=%llx (rx=%llx +%lld) addr=%p\n",
                sig, (unsigned long long)pc, (unsigned long long)rx, (long long)(pc - rx), info->si_addr);
        for (int i = 0; i < ncpus; i++) {
            fprintf(stderr, "  cpu %d: guest_pc=%llx el=%u sctlr=%llx\n",
                    i, (unsigned long long)cpus[i].pc, cpus[i].el, (unsigned long long)cpus[i].sctlr_el1);
        }
        fflush(stderr);
    }
    struct sigaction *prior = sig == SIGILL ? &prior_ill : sig == SIGBUS ? &prior_bus : &prior_segv;
    sigaction(sig, prior, NULL);
}

static void prepare_cpu_thread(void) {
    static __thread int done;
    if (done) return;
    done = 1;
    stack_t ss = {.ss_sp = malloc(1u << 16), .ss_size = 1u << 16, .ss_flags = 0};
    if (ss.ss_sp) sigaltstack(&ss, NULL);
    sigset_t set;
    sigfillset(&set);
    sigdelset(&set, SIGSEGV);
    sigdelset(&set, SIGBUS);
    sigdelset(&set, SIGILL);
    sigdelset(&set, SIGTRAP);
    sigdelset(&set, SIGFPE);
    pthread_sigmask(SIG_BLOCK, &set, NULL);
}

void vm_vm_set_display_layer(void *layer) {
    // The Android presenter copies frames itself, only remember the handle
    pthread_mutex_lock(&display_lock);
    display_layer = layer;
    display_layer_set = 1;
    VmFbDisplay *fb = atomic_load_explicit(&display_fb, memory_order_acquire);
    if (fb) vm_fb_set_surface(fb, layer);
    pthread_mutex_unlock(&display_lock);
}

// Frame limit is kept by the Java presenter, accept and store it for API parity
void vm_vm_set_display_frame_limit(unsigned fps) {
    (void)fps;
}

int vm_vm_display_size(uint32_t *w, uint32_t *h) {
    VmFbDisplay *fb = atomic_load_explicit(&display_fb, memory_order_acquire);
    if (!fb) return -1;
    const uint8_t *px = NULL;
    uint32_t fw = 0, fh = 0, st = 0;
    if (vm_fb_display_lock_frame(fb, &px, &fw, &fh, &st, NULL) != 0) return -1;
    vm_fb_display_unlock_frame(fb);
    if (w) *w = fw;
    if (h) *h = fh;
    return 0;
}

uint64_t vm_vm_display_frames(void) {
    VmFbDisplay *fb = atomic_load_explicit(&display_fb, memory_order_acquire);
    return fb ? vm_fb_frames(fb) : 0;
}

int vm_vm_save_png(const char *path) {
    VmFbDisplay *fb = atomic_load_explicit(&display_fb, memory_order_acquire);
    return fb ? vm_fb_save_png(fb, path) : -1;
}

int vm_vm_create(const VmVmConfig *c, char *err, size_t errlen) {
    if (!c)
        return fail(err, errlen, "Missing VM config.");
    if (c->machine_type && !strcmp(c->machine_type, "vmapple"))
        return fail(err, errlen, "vmapple board isn't ported to vm yet.");
    if (!c->code_fd || !c->vars_fd)
        return fail(err, errlen, "UEFI firmware (code.fd) and NVRAM (vars.fd) are required.");

    atomic_store(&stop_requested, 0);

    struct sigaction ill = {.sa_flags = SA_SIGINFO | SA_ONSTACK};
    ill.sa_sigaction = on_ill;
    sigaction(SIGILL, &ill, &prior_ill);
    sigaction(SIGBUS, &ill, &prior_bus);
    sigaction(SIGSEGV, &ill, &prior_segv);
    signal(SIGPIPE, SIG_IGN);

    for (ndisks = 0; ndisks < c->ndrives; ndisks++) {
        const VmDriveConfig *d = &c->drives[ndisks];
        if (vm_disk_open(&disks[ndisks], d->file, 0, d->readonly, d->format) != 0) {
            snprintf(err, errlen, "Cannot open disk image: %s", d->file);
            return -1;
        }
    }

    size_t jit = c->jit_bytes;
    int r = vm_machine_init(&m, jit);
    if (r != 0) return fail(err, errlen, "Cannot initialize ARM64 JIT region (is JIT active?).");

    m.log = c->log;
    m.allow_el0_currentel = 1; // Windows user mode reads CurrentEL, return zero there
    m.stats_interval = c->stats_interval;
    if (getenv("VM_SLOW_MEM")) m.slow_mem = 1;
    ncpus = c->ncpus < 1 ? 1 : c->ncpus > VM_MAX_CPUS ? VM_MAX_CPUS : c->ncpus;
    m.big_lock_on = ncpus > 1 && getenv("VM_BIG_LOCK") != NULL;

    uint64_t ram_bytes = (c->ram_mb ? c->ram_mb : 4096ULL) << 20;
    static const uint8_t mac[6] = {0x02, 0x57, 0x49, 0x4e, 0x00, 0x01};
    if (vm_virt_create(&board, &m, cpus, ncpus, ram_bytes, c->prealloc_ram, c->code_fd, c->vars_fd, disks, c->drives, c->ndrives, c->boot_order, mac, c->enable_sound, c->enable_virtual_display, c->pc_name) != 0) {
        return fail(err, errlen, "Cannot create virtual ARM64 Windows board (insufficient RAM or missing firmware).");
    }
    vm_virt_reset_cpu(&board);

    if (board.net && !c->no_net) {
        vm_net_set_hostfwd(c->hostfwd);
        if (vm_net_attach(&m, board.net) == 0) net_on = 1;
        else fprintf(stderr, "vm: user-mode SLIRP networking unavailable\n");
    }
    if (board.usb) board.usb->mouse_relative = c->mouse_relative;
    if (board.hda && c->enable_sound) vm_audio_attach_hda(board.hda);
    board.poll = board_poll;

    pthread_mutex_lock(&display_lock);
    if (display_layer_set && board.fb) vm_fb_set_surface(board.fb, display_layer);
    atomic_store_explicit(&display_fb, board.fb, memory_order_release);
    pthread_mutex_unlock(&display_lock);

    return 0;
}

static void *kicker_thread(void *unused) {
    (void)unused;
    while (!atomic_load_explicit(&stop_requested, memory_order_relaxed)) {
        usleep(1000);
        vm_machine_kick_all(&m);
    }
    return NULL;
}

static void *secondary_thread(void *arg) {
    VmCpu *c = arg;
    prepare_cpu_thread();
    int r = vm_run(c);
    if (!c->halted) {
        fprintf(stderr, "vm: cpu %u stopped (%s) at pc=%llx el=%u\n",
                c->index, vm_vm_reason_name(r), (unsigned long long)c->pc, c->el);
    }
    return NULL;
}

static void spawn_secondaries(void) {
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 8u << 20);
    for (int i = 1; i < ncpus; i++) {
        pthread_create(&sec_threads[i], &attr, secondary_thread, &cpus[i]);
    }
    pthread_attr_destroy(&attr);
}

static void join_secondaries(void) {
    for (int i = 1; i < ncpus; i++) {
        cpus[i].halted = 1;
        vm_cpu_wake(&cpus[i]);
    }
    vm_machine_kick_all(&m);
    for (int i = 1; i < ncpus; i++) {
        if (sec_threads[i]) {
            pthread_join(sec_threads[i], NULL);
            sec_threads[i] = 0;
        }
    }
}

void vm_vm_flush_disks(void) {
    for (int i = 0; i < ndisks; i++) vm_disk_sync(&disks[i]);
}

int vm_vm_run_cpu0(void) {
    prepare_cpu_thread();
    for (;;) {
        int r = vm_run(&cpus[0]);
        vm_vm_flush_disks();
                // PSCI SYSTEM_RESET sets halted == 2, perform warm reboot without tearing down RAM/JIT!
        if (cpus[0].halted == 2 && !atomic_load(&stop_requested)) {
            fprintf(stderr, "vm: guest requested PSCI SYSTEM_RESET, rebooting...\n");
            join_secondaries();
                        // Reset GIC, ITS, PCIe, and pflash state for warm reboot
            if (board.gic) {
                pthread_mutex_lock(&board.gic->mu);
                board.gic->ctlr = 0;
                memset(board.gic->enabled, 0, sizeof board.gic->enabled);
                memset(board.gic->latch, 0, sizeof board.gic->latch);
                memset(board.gic->level, 0, sizeof board.gic->level);
                memset(board.gic->active, 0, sizeof board.gic->active);
                memset(board.gic->spi_on, 0, sizeof board.gic->spi_on);
                for (int c = 0; c < VM_MAX_CPUS; c++) {
                    memset(&board.gic->cpu[c], 0, sizeof board.gic->cpu[c]);
                    board.gic->cpu[c].waker = 6;
                    for (int q = 0; q < 16; q++) board.gic->cpu[c].edge[q] = 1;
                    m.percpu[c].irq_line = 0;
                    m.percpu[c].fiq_line = 0;
                }
                pthread_mutex_unlock(&board.gic->mu);
            }
            vm_gicv3_its_reset(board.its);
            if (board.gpu) vm_virtio_reset(board.gpu);
            vm_pcie_reset(board.pcie);
            if (board.flash1) {
                board.flash1->cmd = 0xff;
                board.flash1->wcycle = 0;
                board.flash1->status = 0x80;
            }
            if (board.fb) {
                pthread_mutex_lock(&board.fb->mu);
                board.fb->active = 0;
                pthread_mutex_unlock(&board.fb->mu);
            }
            vm_virt_reset_cpu(&board);
            m.flush_pending = 1;
            spawn_secondaries();
            continue;
        }
        return r;
    }
}

static void *cpu0_thread(void *unused) {
    (void)unused;
    int r = vm_vm_run_cpu0();
    atomic_store(&stop_requested, 1);
    join_secondaries();
    if (board.gpu) vm_virtio_reset(board.gpu);
    if (exit_cb) exit_cb(r);
    return NULL;
}

void vm_vm_start(int spawn_cpu0, void (*on_exit)(int reason)) {
    exit_cb = on_exit;
    spawn_secondaries();
    pthread_t kt;
    pthread_create(&kt, NULL, kicker_thread, NULL);
    pthread_detach(kt);
    if (spawn_cpu0) {
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 8u << 20);
        pthread_t ct;
        pthread_create(&ct, &attr, cpu0_thread, NULL);
        pthread_detach(ct);
        pthread_attr_destroy(&attr);
    }
}

void vm_vm_stop(void) {
    atomic_store(&stop_requested, 1);
    vm_audio_shutdown();
    for (int i = 0; i < ncpus; i++) cpus[i].halted = 3;
    vm_machine_kick_all(&m);
    for (int i = 0; i < ncpus; i++) vm_cpu_wake(&cpus[i]);
    vm_vm_flush_disks();
}

void vm_vm_power_button(void) {
    vm_virt_power_button(&board);
}

void vm_vm_key_hid(uint8_t usage, int down) {
    if (board.usb) vm_xhci_key(board.usb, usage, down);
}

void vm_vm_key_linux(uint16_t code, int down) {
    if (board.usb) vm_xhci_key_linux(board.usb, code, down);
}

void vm_vm_mouse(int dx, int dy, uint8_t buttons, int8_t wheel) {
    if (board.usb) vm_xhci_mouse(board.usb, dx, dy, buttons, wheel);
}

void vm_vm_tablet(double x_norm, double y_norm, uint8_t buttons, int8_t wheel) {
    if (!board.usb) return;
    if (x_norm < 0.0) x_norm = 0.0;
    if (x_norm > 1.0) x_norm = 1.0;
    if (y_norm < 0.0) y_norm = 0.0;
    if (y_norm > 1.0) y_norm = 1.0;
    int ax = (int)(x_norm * 32767.0 + 0.5);
    int ay = (int)(y_norm * 32767.0 + 0.5);
    vm_xhci_tablet(board.usb, ax, ay, buttons, wheel);
}

void vm_vm_usb_stats(int *kbd_ready, int *tab_ready, uint64_t *delivered) {
    VmXhci *x = board.usb;
    if (!x) {
        if (kbd_ready) *kbd_ready = 0;
        if (tab_ready) *tab_ready = 0;
        if (delivered) *delivered = 0;
        return;
    }
    pthread_mutex_lock(&x->mu);
    int ks = x->kbd_slot;
    int ts = x->tab_slot;
    if (kbd_ready) *kbd_ready = (ks >= 1 && ks <= VM_XHCI_SLOTS && x->slots[ks].ep_running[3]) ? 1 : 0;
    if (tab_ready) *tab_ready = (ts >= 1 && ts <= VM_XHCI_SLOTS && x->slots[ts].ep_running[3]) ? 1 : 0;
    if (delivered) *delivered = x->delivered;
    pthread_mutex_unlock(&x->mu);
}

void vm_vm_engine_stats(uint64_t *jit_used_bytes, uint64_t *jit_cap_bytes,
                           uint64_t *jit_full_flushes, uint64_t *wfi_ticks) {
    if (jit_used_bytes) *jit_used_bytes = (uint64_t)m.jit.used * 4ull;
    if (jit_cap_bytes) *jit_cap_bytes = (uint64_t)m.jit.capacity * 4ull;
    if (jit_full_flushes) *jit_full_flushes = m.stats.flush_full;
    if (wfi_ticks) *wfi_ticks = m.stats.wfi_ticks;
}
