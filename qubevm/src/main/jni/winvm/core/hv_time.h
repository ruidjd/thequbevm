// Host monotonic clock in 24 MHz ticks for the Android port
#ifndef HENGEVM_HV_TIME_H
#define HENGEVM_HV_TIME_H

#include <stdint.h>
#include <time.h>

// Monotonic clock scaled to 24 MHz ticks, the guest counter frequency
static inline uint64_t hv_ticks(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 24000000ull + (uint64_t)ts.tv_nsec * 24ull / 1000ull;
}

#endif
