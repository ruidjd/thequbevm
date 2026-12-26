// Diagnostic for a guest that stops taking interrupts (a spin with them masked)
#include "stall.h"

#include <stdio.h>
#include <string.h>

#include "dispatch.h"
#include "hv_time.h"
#include "mmu.h"

// Read guest virtual memory without faulting the guest. Returns 0 on success.
static int peek(HvCpu *cpu, uint64_t va, void *out, size_t len) {
    uint8_t *dst = out;
    while (len) {
        size_t n = 4096 - (va & 4095);
        if (n > len) n = len;
        HvWalk w;
        hv_mmu_walk(cpu, va, HV_ACC_READ, cpu->el, &w);
        const void *p = w.fsc ? NULL : hv_phys_ptr(cpu->m, w.pa, n);
        if (!p) return -1;
        memcpy(dst, p, n);
        dst += n, va += n, len -= n;
    }
    return 0;
}

// The PE image holding addr: its PDB name and the offset into it
static void name_module(HvCpu *cpu, const char *what, uint64_t addr) {
    for (uint64_t base = addr & ~0xfffull; addr - base < (64u << 20) && base <= addr; base -= 0x1000) {
        uint16_t mz = 0, magic = 0;
        uint32_t lfanew = 0, sig = 0, size = 0, dir[2] = {0, 0};
        if (peek(cpu, base, &mz, 2) || mz != 0x5a4d) continue;
        if (peek(cpu, base + 0x3c, &lfanew, 4) || lfanew > 0x800) continue;
        if (peek(cpu, base + lfanew, &sig, 4) || sig != 0x4550) continue;
        uint64_t opt = base + lfanew + 24;
        if (peek(cpu, opt, &magic, 2) || magic != 0x20b) continue;
        if (peek(cpu, opt + 56, &size, 4) || addr - base >= size) continue;
        char name[96] = "?";
        if (!peek(cpu, opt + 160, dir, 8) && dir[0]) {
            for (uint32_t i = 0; i < dir[1] / 28 && i < 8; i++) {
                uint32_t type = 0, rva = 0, rsds = 0;
                uint64_t entry = base + dir[0] + i * 28;
                if (peek(cpu, entry + 12, &type, 4) || type != 2) continue; // CodeView
                if (peek(cpu, entry + 20, &rva, 4) || peek(cpu, base + rva, &rsds, 4) || rsds != 0x53445352) continue;
                for (size_t k = 0; k + 1 < sizeof name; k++) {
                    if (peek(cpu, base + rva + 24 + k, &name[k], 1)) name[k] = 0;
                    name[k + 1] = 0;
                    if (!name[k]) break;
                }
                break;
            }
        }
        fprintf(stderr, "%s is %s+0x%llx (image base %llx, size %x)\n", what, name,
                (unsigned long long)(addr - base), (unsigned long long)base, size);
        return;
    }
    fprintf(stderr, "%s %llx is in no PE image found\n", what, (unsigned long long)addr);
}

static void dump_code(HvCpu *cpu, const char *what, uint64_t from, int words) {
    for (int i = 0; i < words; i += 8) {
        fprintf(stderr, "%s %llx:", what, (unsigned long long)(from + i * 4));
        for (int k = i; k < i + 8 && k < words; k++) {
            uint32_t insn;
            if (peek(cpu, from + k * 4, &insn, 4)) fprintf(stderr, " ????????");
            else fprintf(stderr, " %08x", insn);
        }
        fprintf(stderr, "\n");
    }
}

void hv_stall_check(HvCpu *cpu) {
    static uint64_t next, last_irqs;
    static int dumps;
    uint64_t now = hv_ticks(), irqs = cpu->m->stats.interrupts;
    if (now < next) return;
    int stalled = next && irqs == last_irqs;
    next = now + 10 * 24000000ull;
    last_irqs = irqs;
    if (!stalled || dumps >= 3) return;
    dumps++;

    hv_fp_leave(cpu);
    fprintf(stderr, "stall: no interrupt taken for 10s: el%u pc %llx sp %llx daif %llx vbar %llx\n", cpu->el,
            (unsigned long long)cpu->pc, (unsigned long long)cpu->sp, (unsigned long long)cpu->daif,
            (unsigned long long)cpu->vbar_el1);
    for (int i = 0; i < 31; i += 4) {
        fprintf(stderr, "stall:");
        for (int k = i; k < i + 4 && k < 31; k++) fprintf(stderr, " x%-2d %016llx", k, (unsigned long long)cpu->x[k]);
        fprintf(stderr, "\n");
    }
    name_module(cpu, "stall: pc", cpu->pc);
    name_module(cpu, "stall: lr", cpu->x[30]);
    dump_code(cpu, "stall: code", cpu->pc - 64, 40);
    dump_code(cpu, "stall: caller", cpu->x[30] - 32, 16);
    fflush(stderr);
    hv_fp_enter(cpu);
}

// Index of the instruction that completes 0xc000000f (no such file) or
// 0xc000000e (no such device) in a register, or -1.
static int status_site(const uint32_t *code, uint32_t n, uint32_t *status) {
    for (uint32_t i = 0; i < n; i++) {
        uint32_t d = code[i] & 31;
        if ((code[i] & ~31u) == 0x320217e0u) return *status = 0xc000000f, (int)i; // MOV Wd, #0xc000000f
        for (uint32_t low = 0xe; low <= 0xf; low++) {
            uint32_t movz_hi = 0x52b80000u | d, movk_hi = 0x72b80000u | d;
            uint32_t movz_lo = 0x52800000u | low << 5 | d, movk_lo = 0x72800000u | low << 5 | d;
            for (uint32_t k = i + 1; k < n && k < i + 4; k++)
                if ((code[i] == movz_hi && code[k] == movk_lo) || (code[i] == movz_lo && code[k] == movk_hi))
                    return *status = 0xc0000000u | low, (int)k;
        }
    }
    return -1;
}

void hv_status_probe(HvCpu *cpu, uint64_t va, const uint32_t *code, uint32_t n) {
    static int sites;
    static uint64_t seen[64];
    uint32_t status;
    int at = status_site(code, n, &status);
    if (at < 0) return;
    uint64_t pc = va + 4ull * (uint32_t)at;
    for (int i = 0; i < 64; i++)
        if (seen[i] == pc) return;
    if (sites >= 64) return;
    seen[sites++] = pc;

    hv_fp_leave(cpu);
    fprintf(stderr, "status: %d: block uses %08x at %llx, el%u x0=%llx x1=%llx x2=%llx x3=%llx x19=%llx x20=%llx\n", sites,
            status, (unsigned long long)pc, cpu->el, (unsigned long long)cpu->x[0], (unsigned long long)cpu->x[1],
            (unsigned long long)cpu->x[2], (unsigned long long)cpu->x[3], (unsigned long long)cpu->x[19],
            (unsigned long long)cpu->x[20]);
    name_module(cpu, "status: site", pc);
    name_module(cpu, "status: lr", cpu->x[30]);
    dump_code(cpu, "status: code", pc - 96, 48);
    uint64_t fp = cpu->x[29];
    for (int i = 0; i < 8 && fp; i++) {
        uint64_t frame[2];
        if (peek(cpu, fp, frame, sizeof frame) || !frame[1]) break;
        name_module(cpu, "status: frame", frame[1]);
        if (frame[0] <= fp) break;
        fp = frame[0];
    }
    fflush(stderr);
    hv_fp_enter(cpu);
}
