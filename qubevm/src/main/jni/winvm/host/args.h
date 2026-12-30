// SPDX-License-Identifier, GPL-2.0-or-later
#ifndef HV_ARGS_H
#define HV_ARGS_H

#include "winvm.h"

// Parse QEMU-style arguments into cfg. argv has no program name.
// The strings are modified in place and cfg points into them, so keep them alive.
// Returns 0 on success, -1 with a message in err.
int hv_args_parse(int argc, char **argv, HvWinVmConfig *cfg, char *err, size_t errlen);

#endif
