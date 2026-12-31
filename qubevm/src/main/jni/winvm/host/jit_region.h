#ifndef HENGEVM_JIT_REGION_H
#define HENGEVM_JIT_REGION_H

#include <stddef.h>
#include <stdint.h>

// One executable region for translated blocks. Blocks are appended and never
// freed one by one; the whole region is reset when it fills.
// Android uses one read+write+exec mapping (rw_diff is 0), or a split memfd
// mapping (rx executable view, rw writable view) when read+write+exec is refused.
typedef struct HvJitRegion {
    uint32_t *base;     /* executable addresses */
    intptr_t rw_diff;   /* writable alias = base + rw_diff (bytes), or 0 */
    size_t capacity;    /* in instructions */
    size_t used;        /* in instructions */
    size_t limit;       /* in instructions; 0: all of it (HV_JIT_CAP: a smaller cache in the same region, to compare) */
    int owned;          /* mapped here (closed here) rather than handed in */
} HvJitRegion;

int hv_jit_region_open(HvJitRegion *region, size_t bytes);
// Use memory the host already has: rx executable, rw a writable alias of it (or rx itself)
int hv_jit_region_attach(HvJitRegion *region, void *rx, void *rw, size_t bytes);
void hv_jit_region_close(HvJitRegion *region);

// Copy instructions to start and make them runnable
void hv_jit_write(HvJitRegion *region, uint32_t *start, const void *src, size_t bytes);
void hv_jit_finish(HvJitRegion *region, uint32_t *start, size_t words);

// Every core drops what it fetched before now, 0 when done
int hv_jit_sync_cores(void);

// Space for words instructions, or NULL when the region is full
uint32_t *hv_jit_reserve(HvJitRegion *region, size_t words);
void hv_jit_reset(HvJitRegion *region);

#endif
