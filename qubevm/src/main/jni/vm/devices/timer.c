#include "timer.h"

#include "sysreg.h"

static uint64_t one(VmGic *g, int c, int ppi, uint64_t ctl, uint64_t cval, uint64_t now, uint64_t offset) {
    int enabled = (ctl & 1) && !(ctl & 2);
    int fired = enabled && now - offset >= cval;
    vm_gicv3_set_ppi(g, c, ppi, fired);
    /* Deadline in host counter units; nothing to wait for if off or already firing. */
    return enabled && !fired ? cval + offset : 0;
}

uint64_t vm_timer_update(VmGic *g, VmCpu *cpu) {
    uint64_t now = vm_counter();
    uint64_t v = one(g, (int)cpu->index, VM_PPI_VTIMER, cpu->cntv_ctl, cpu->cntv_cval, now, cpu->cntvoff);
    uint64_t p = one(g, (int)cpu->index, VM_PPI_PTIMER, cpu->cntp_ctl, cpu->cntp_cval, now, 0);
    if (!v) return p;
    if (!p) return v;
    return v < p ? v : p;
}
