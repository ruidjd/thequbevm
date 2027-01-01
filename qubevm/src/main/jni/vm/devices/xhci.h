#ifndef HENGEVM_XHCI_H
#define HENGEVM_XHCI_H

#include <pthread.h>
#include <stdatomic.h>

#include "pcie.h"
#include "usb_msc.h"

// xHCI 1.0 USB host controller (MSI-X + INTx) with,
// - Port 1, USB HID Boot Keyboard
// - Port 2, USB HID relative mouse (L/R/M buttons, scroll wheel)
// Ports 4 to 7, USB mass storage (disk or CD drive)
// Zero guest drivers required in EDK2 UEFI or Windows 11 ARM64.
#define VM_XHCI_SLOTS 8
#define VM_XHCI_STORAGE 4
#define VM_XHCI_PORTS (3 + VM_XHCI_STORAGE)
#define VM_XHCI_INTRS 4
#define VM_XHCI_EPS 32 // device context index 1..31
#define VM_XHCI_REPORTS 256
typedef struct VmXhciRing {
    uint64_t dequeue; // guest PA of the next TRB
    int ccs;          // consumer cycle state
} VmXhciRing;

typedef struct VmXhciSlot {
    int used;
    int port;         // 1 keyboard, 2 mouse, 3 unused, 4 and up storage
    int configured;
    uint8_t protocol; // 0 = boot, 1 = report
    uint8_t idle;
    VmXhciRing ep[VM_XHCI_EPS];
    int ep_running[VM_XHCI_EPS];
} VmXhciSlot;

typedef struct VmXhci {
    VmPciDev pci;
    VmMachine *m;
        // operational
    uint32_t usbcmd, usbsts, dnctrl, config;
    uint64_t dcbaap;
    VmXhciRing cmd;
    int cmd_running;
    uint32_t portsc[VM_XHCI_PORTS];
        // interrupters and their event rings
    struct VmXhciIntr {
        uint32_t iman, imod, erstsz;
        uint64_t erstba, erdp;
        uint64_t seg_base;
        uint32_t seg_size, seg_index, index;
        int pcs;
    } intr[VM_XHCI_INTRS];

    VmXhciSlot slots[VM_XHCI_SLOTS + 1];
    int kbd_slot;
    int mouse_slot;

    pthread_mutex_t mu;
        // Port 1 keyboard reports (8 bytes each)
    uint8_t reports[VM_XHCI_REPORTS][8];
    uint32_t rhead, rtail;
    uint8_t state[8];
    // port 2 mouse reports are buttons then x then y then wheel
    uint8_t mouse_reports[VM_XHCI_REPORTS][4];
    uint32_t mhead, mtail;
    uint8_t mouse_state[4];
    uint64_t delivered;

    VmUsbMsc msc[VM_XHCI_STORAGE]; // ports 4 to 7
    uint8_t msc_buf[65536];
} VmXhci;

VmXhci *vm_xhci_create(VmMachine *m, VmPcie *bus);
// Any thread, HID usage page 7 key down/up (e.g. 4 = A, 0xe0-0xe7 modifiers).
void vm_xhci_key(VmXhci *x, uint8_t usage, int down);
// relative movement of the port 2 mouse
void vm_xhci_mouse(VmXhci *x, int dx, int dy, uint8_t buttons, int8_t wheel);
// Plug a disk or CD drive before the guest runs. Returns the port number, or a negative value on failure
int vm_xhci_attach_storage(VmXhci *x, VmDisk *disk, int cdrom);
// CPU thread, handle hotplug and hand waiting input reports to the guest.
void vm_xhci_poll(VmXhci *x);

#endif
