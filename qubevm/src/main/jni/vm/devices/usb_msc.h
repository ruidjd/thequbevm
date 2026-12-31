// License GPL, see COPYING
// USB mass storage with SCSI commands, as a disk or a CD drive
#ifndef VM_USB_MSC_H
#define VM_USB_MSC_H

#include <stdint.h>

#include "disk.h"

typedef struct VmUsbMsc {
    VmDisk *disk;          // NULL when nothing is on this port
    int cdrom;             // 2048 byte sectors, read only, SCSI type 5

    int state;             // current stage
    uint32_t tag;
    uint32_t host_len;     // bytes the host still expects
    uint32_t residue;      // expected minus transferred
    uint8_t status;        // CSW status, 0 passed, 1 failed

    // data comes from the reply buffer or from the disk
    int from_disk;
    uint64_t disk_off;
    uint64_t left;
    uint8_t reply[512];
    uint32_t reply_off;

    uint8_t sense_key, asc, ascq;
} VmUsbMsc;

enum { VM_MSC_CBW, VM_MSC_DATA_IN, VM_MSC_DATA_OUT, VM_MSC_CSW };

void vm_usb_msc_reset(VmUsbMsc *s);
// Host to device, a CBW or data. Returns the bytes taken, negative if none is wanted now
int vm_usb_msc_out(VmUsbMsc *s, const uint8_t *buf, uint32_t len);
// Device to host, data or the CSW. Returns the bytes written, negative if nothing to send yet
int vm_usb_msc_in(VmUsbMsc *s, uint8_t *buf, uint32_t max);

#endif
