// SPDX-License-Identifier, GPL-2.0-or-later
// QEMU-style command line for the WinVM engine
#include "args.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DRIVES 4
#define MAX_PROPS 8

typedef struct { char *key, *val; } Prop;
typedef struct { char *head; Prop p[MAX_PROPS]; int n; } Opt;
typedef struct { const char *id, *file; int pflash, readonly; } Drive;

#define FAIL(...) do { snprintf(err, errlen, __VA_ARGS__); return -1; } while (0)

// Cut the next comma separated item in place, ",," stands for a literal comma
static char *next_item(char **s) {
    char *start = *s, *r = *s, *w = *s;
    if (!start) return NULL;
    while (*r) {
        if (*r == ',') {
            if (r[1] != ',') break;
            r++;
        }
        *w++ = *r++;
    }
    *s = *r ? r + 1 : NULL;
    *w = '\0';
    return start;
}

// Split "head,key=val,..." where the head is optional
static int split(char *s, Opt *o) {
    memset(o, 0, sizeof(*o));
    char *item;
    int first = 1;
    while ((item = next_item(&s)) != NULL) {
        char *eq = strchr(item, '=');
        if (first && !eq) {
            o->head = item;
        } else {
            if (!eq || o->n >= MAX_PROPS) return -1;
            *eq = '\0';
            o->p[o->n].key = item;
            o->p[o->n].val = eq + 1;
            o->n++;
        }
        first = 0;
    }
    return 0;
}

static const char *prop(const Opt *o, const char *key) {
    for (int i = 0; i < o->n; i++)
        if (!strcmp(o->p[i].key, key)) return o->p[i].val;
    return NULL;
}

// Positive integer with an optional M or G suffix, result in units of M
static long number(const char *s, int allow_suffix) {
    char *end;
    long v = strtol(s, &end, 10);
    if (end == s || v <= 0 || v > 1048576) return -1;
    if (allow_suffix && (*end == 'G' || *end == 'g')) { v *= 1024; end++; }
    else if (allow_suffix && (*end == 'M' || *end == 'm')) end++;
    return *end ? -1 : v;
}

int hv_args_parse(int argc, char **argv, HvWinVmConfig *cfg, char *err, size_t errlen) {
    Drive drives[MAX_DRIVES];
    int ndrives = 0, ndisks = 0, npflash = 0;

    memset(cfg, 0, sizeof(*cfg));
    cfg->ncpus = 4;
    cfg->ram_mb = 4096;
    cfg->jit_bytes = (size_t)128 << 20;
    cfg->no_net = 1;

    // every supported option takes exactly one value
    for (int i = 0; i < argc; i += 2) {
        const char *name = argv[i];
        if (i + 1 >= argc) FAIL("Missing value for %s", name);
        char *val = argv[i + 1];

        if (!strcmp(name, "-m")) {
            long v = number(val, 1);
            if (v < 0) FAIL("Bad memory size: %s", val);
            cfg->ram_mb = (uint64_t)v;
        } else if (!strcmp(name, "-smp")) {
            long v = number(val, 0);
            if (v < 0) FAIL("Bad CPU count: %s", val);
            cfg->ncpus = (int)v;
        } else if (!strcmp(name, "-nic")) {
            if (strcmp(val, "none")) FAIL("Networking is not available yet: -nic %s", val);
        } else {
            Opt o;
            if (split(val, &o)) FAIL("Cannot parse the value of %s", name);

            if (!strcmp(name, "-accel")) {
                const char *tb = prop(&o, "tb-size");
                if (!o.head || strcmp(o.head, "tcg")) FAIL("Only -accel tcg is supported");
                if (tb) {
                    long v = number(tb, 0);
                    if (v < 0) FAIL("Bad tb-size: %s", tb);
                    cfg->jit_bytes = (size_t)v << 20;
                }
            } else if (!strcmp(name, "-drive")) {
                const char *type = prop(&o, "if"), *ro = prop(&o, "readonly");
                const char *file = prop(&o, "file");
                if (!file || !*file) FAIL("-drive needs file=");
                if (type && !strcmp(type, "pflash")) {
                    // first pflash is the firmware code, second is the NVRAM
                    if (npflash == 0) cfg->code_fd = file;
                    else if (npflash == 1) cfg->vars_fd = file;
                    else FAIL("Only two pflash drives are supported");
                    npflash++;
                } else if (type && !strcmp(type, "none")) {
                    if (ndrives >= MAX_DRIVES || !prop(&o, "id")) FAIL("Bad -drive: needs id=, up to %d drives", MAX_DRIVES);
                    drives[ndrives].id = prop(&o, "id");
                    drives[ndrives].file = file;
                    drives[ndrives].readonly = ro && !strcmp(ro, "on");
                    ndrives++;
                } else {
                    FAIL("-drive needs if=pflash or if=none");
                }
            } else if (!strcmp(name, "-device")) {
                if (!o.head) FAIL("-device needs a device name");
                int nvme = !strcmp(o.head, "nvme");
                int virtio = !strcmp(o.head, "virtio-blk-pci");
                if (nvme || virtio) {
                    const char *id = prop(&o, "drive"), *file = NULL;
                    int ro = 0;
                    for (int k = 0; id && k < ndrives; k++)
                        if (!strcmp(drives[k].id, id)) { file = drives[k].file; ro = drives[k].readonly; }
                    if (!file) FAIL("%s needs drive= naming an earlier -drive", o.head);
                    if (ndisks == 0) { cfg->disk0 = file; cfg->disk0_virtio = virtio; cfg->disk0_readonly = ro; }
                    else if (ndisks == 1) { cfg->disk1 = file; cfg->disk1_virtio = virtio; cfg->disk1_readonly = ro; }
                    else FAIL("The board has only two disk slots");
                    ndisks++;
                } else if (!strcmp(o.head, "intel-hda")) {
                    cfg->enable_sound = 1;
                } else if (!strcmp(o.head, "ramfb")) {
                    // the board always has ramfb
                } else if (!strcmp(o.head, "virtio-gpu-pci")) {
                    cfg->enable_virtual_display = 1;
                } else {
                    FAIL("Unsupported device: %s", o.head);
                }
            } else {
                FAIL("Unsupported option: %s", name);
            }
        }
    }
    if (!cfg->code_fd || !cfg->vars_fd) FAIL("Two pflash drives (firmware and NVRAM) are required");
    return 0;
}
