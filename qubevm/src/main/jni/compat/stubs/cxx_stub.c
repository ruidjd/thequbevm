// QUBE: stands in for the hidden system libc++.so. Defines only the C++ runtime
// symbols that libvulkan_panfrost.so imports (libc provides the rest).
#include <stddef.h>
#include <stdlib.h>

#define EXPORT __attribute__((visibility("default")))

EXPORT void *_Znwm(size_t n)                 /* operator new(size_t) */
{
    void *p = malloc(n ? n : 1);
    if (!p) abort();
    return p;
}
EXPORT void _ZdlPvm(void *p, size_t n)       /* operator delete(void*, size_t) */
{
    (void)n;
    free(p);
}

struct cxa_eh_globals { void *caught; unsigned int uncaught; };
static _Thread_local struct cxa_eh_globals eh_globals;
EXPORT struct cxa_eh_globals *__cxa_get_globals(void)      { return &eh_globals; }
EXPORT struct cxa_eh_globals *__cxa_get_globals_fast(void) { return &eh_globals; }
EXPORT void (*__cxa_terminate_handler)(void) = abort;
