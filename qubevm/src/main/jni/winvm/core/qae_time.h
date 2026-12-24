/*
Copyright (C) Rhn 2026
 */

#ifndef QAE_TIME_H
#define QAE_TIME_H

#include <stdint.h>
#include <time.h>

// monotonic clock scaled to 24 MHz ticks
static inline uint64_t qae_host_ticks(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t) ts.tv_sec * 24000000ull + (uint64_t) ts.tv_nsec * 24ull / 1000ull;
}

#endif
