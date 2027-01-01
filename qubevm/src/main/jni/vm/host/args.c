// SPDX-License-Identifier, GPL-2.0-or-later
// QEMU-style command line for the VM engine
#include "args.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define MAX_DRIVES VM_MAX_DRIVES
#define MAX_PROPS 8

typedef struct { char *key, *val; } Prop;
typedef struct { char *head; Prop p[MAX_PROPS]; int n; } Opt;
typedef struct { const char *id, *file; int readonly, cdrom, used, format, usb, skip; } Drive;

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

static int is_iso(const char *path) {
    size_t len = strlen(path);
    if (len < 4) return 0;
    return strcasecmp(path + len - 4, ".iso") == 0;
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

// Add one guest disk, the board has two PCI slots and four USB ports
static int add_disk(VmVmConfig *cfg, const char *file, int bus, int cdrom, int readonly, int bootindex, char *err, size_t errlen) {
    int same = 0;
    for (int i = 0; i < cfg->ndrives; i++) same += (cfg->drives[i].bus == VM_BUS_USB) == (bus == VM_BUS_USB);
    if (bus == VM_BUS_USB && same >= VM_MAX_DRIVES - VM_MAX_PCI_DRIVES) FAIL("Only 4 USB drives are supported");
    if (bus != VM_BUS_USB && same >= VM_MAX_PCI_DRIVES) FAIL("Only 2 NVMe or virtio disks are supported");
    if (cdrom && bus != VM_BUS_USB) FAIL("media=cdrom needs -device usb-storage: %s", file);
    cfg->drives[cfg->ndrives++] = (VmDriveConfig){file, bus, cdrom, readonly || cdrom, bootindex};
    return 0;
}

// Boot letters, c is hard disk and d is CD drive
static int set_boot(VmVmConfig *cfg, const char *s, char *err, size_t errlen) {
    size_t n = strlen(s);
    if (!n || n >= sizeof cfg->boot_order || strspn(s, "cd") != n)
        FAIL("Bad -boot order: %s (use c for disk, d for CD-ROM)", s);
    memcpy(cfg->boot_order, s, n + 1);
    return 0;
}

int vm_args_parse(int argc, char **argv, VmVmConfig *cfg, char *err, size_t errlen) {
    Drive drives[MAX_DRIVES];
    int ndrives = 0, npflash = 0;

    memset(cfg, 0, sizeof(*cfg));
    cfg->ncpus = 4;
    cfg->ram_mb = 4096;
    cfg->jit_bytes = (size_t)128 << 20;
    cfg->machine_type = "virt";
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
        } else if (!strcmp(name, "-cdrom")) {
            if (add_disk(cfg, val, VM_BUS_USB, 1, 1, -1, err, errlen)) return -1;
        } else if (!strcmp(name, "-hda") || !strcmp(name, "-hdb")) {
            if (add_disk(cfg, val, VM_BUS_NVME, 0, 0, -1, err, errlen)) return -1;
        } else if (!strcmp(name, "-jitbuffer")) {
            long v = number(val, 1);
            if (v < 0) FAIL("Bad -jitbuffer size: %s", val);
            cfg->jit_bytes = (size_t)v << 20;
        } else if (!strcmp(name, "-machine")) {
            if (strcmp(val, "virt"))
                FAIL("Unsupported machine type: %s (only virt is supported)", val);
            cfg->machine_type = val;
        } else if (!strcmp(name, "-name")) {
            // taken as is so commas stay part of the name
            cfg->pc_name = val;
        } else if (!strcmp(name, "-nic")) {
            if (!strcmp(val, "none")) cfg->no_net = 1;
            else if (!strcmp(val, "user")) cfg->no_net = 0;
            else if (!strncmp(val, "user,", 5)) {
                cfg->no_net = 0;
                cfg->hostfwd = val + 5;
            } else FAIL("Unsupported -nic option: %s (use none or user)", val);
        } else {
            Opt o;
            if (split(val, &o)) FAIL("Cannot parse the value of %s", name);

            if (!strcmp(name, "-boot")) {
                const char *order = o.head;
                if (!order) order = prop(&o, "order");
                if (!order) FAIL("-boot needs c, d or order=");
                if (set_boot(cfg, order, err, errlen)) return -1;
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
                    const char *media = prop(&o, "media");
                    drives[ndrives].cdrom = 0;
                    drives[ndrives].usb = 0;
                    drives[ndrives].skip = 0;
                    if (media) {
                        if (!strcmp(media, "cdrom")) drives[ndrives].cdrom = 1;
                        else if (!strcmp(media, "usb")) {
                            drives[ndrives].usb = 1;
                            if (is_iso(file)) drives[ndrives].cdrom = 1;
                        }
                        else if (!strcmp(media, "floppy") || !strcmp(media, "shared")) drives[ndrives].skip = 1;
                        else if (strcmp(media, "disk")) FAIL("Bad media: %s", media);
                    }
                    drives[ndrives].used = 0;
                    const char *format = prop(&o, "format");
                    int vhd = format && (!strcmp(format, "vpc") || !strcmp(format, "vhd"));
                    if (format && !vhd && strcmp(format, "raw") && strcmp(format, "qcow2")) FAIL("Unsupported format: %s", format);
                    if (!format) drives[ndrives].format = VM_FORMAT_AUTO;
                    else if (!strcmp(format, "raw")) drives[ndrives].format = VM_FORMAT_RAW;
                    else if (vhd) drives[ndrives].format = VM_FORMAT_VHD;
                    else drives[ndrives].format = VM_FORMAT_QCOW2;
                    drives[ndrives].readonly = 0;
                    if (drives[ndrives].cdrom) drives[ndrives].readonly = 1;
                    if (ro && (!strcmp(ro, "on") || !strcmp(ro, "true"))) drives[ndrives].readonly = 1;
                    ndrives++;
                } else {
                    FAIL("-drive needs if=pflash or if=none");
                }
            } else if (!strcmp(name, "-device")) {
                if (!o.head) FAIL("-device needs a device name");
                const char *ref = prop(&o, "drive");
                int skipped = -1;
                for (int k = 0; ref && k < ndrives; k++)
                    if (!strcmp(drives[k].id, ref) && drives[k].skip) skipped = k;
                if (skipped >= 0) continue; // drive type the board does not have
                // old saved interface names become NVMe
                static const char *const old[] = {"ahci", "ide", "virtio-scsi-pci", "lsi53c895a", "piix3-ide", "piix4-ide", "esp"};
                int bus = -1;
                if (!strcmp(o.head, "nvme")) bus = VM_BUS_NVME;
                else if (!strcmp(o.head, "virtio") || !strcmp(o.head, "virtio-blk-pci")) bus = VM_BUS_VIRTIO;
                else if (!strcmp(o.head, "usb") || !strcmp(o.head, "usb-storage")) bus = VM_BUS_USB;
                for (size_t k = 0; k < sizeof old / sizeof old[0]; k++)
                    if (!strcmp(o.head, old[k])) bus = VM_BUS_NVME;
                if (bus >= 0) {
                    const char *id = prop(&o, "drive"), *bi = prop(&o, "bootindex");
                    Drive *d = NULL;
                    for (int k = 0; id && k < ndrives; k++)
                        if (!strcmp(drives[k].id, id)) d = &drives[k];
                    if (!d || d->used) FAIL("%s needs drive= naming an earlier, unused -drive", o.head);
                    d->used = 1;
                    long index = -1;
                    if (bi) {
                        char *end;
                        index = strtol(bi, &end, 10);
                        if (end == bi || *end || index < 0 || index > 999) FAIL("Bad bootindex: %s", bi);
                    }
                    if (d->cdrom || d->usb) bus = VM_BUS_USB;
                    if (add_disk(cfg, d->file, bus, d->cdrom, d->readonly, (int)index, err, errlen)) return -1;
                    cfg->drives[cfg->ndrives - 1].format = d->format;
                } else if (!strcmp(o.head, "usb-mouse")) {
                    // the board always has the mouse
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
    if (!strcmp(cfg->machine_type, "virt") && (!cfg->code_fd || !cfg->vars_fd))
        FAIL("Two pflash drives (firmware and NVRAM) are required");
    return 0;
}
