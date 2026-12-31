#include <stdio.h>
#include <string.h>

#include "args.h"

static void uart_stdout(void *opaque, uint8_t c) {
    (void)opaque;
    fputc(c, stdout);
    fflush(stdout);
}

int vm_vm_main(int argc, char **argv) {
    VmVmConfig cfg;
    char err[512] = {0};
    if (vm_args_parse(argc, argv, &cfg, err, sizeof err) != 0 ||
        vm_vm_create(&cfg, err, sizeof err) != 0) {
        fputs("vm: ", stderr);
        fputs(err, stderr);
        fputc('\n', stderr);
        return 1;
    }
    vm_vm_board()->uart->output = uart_stdout;
    vm_vm_start(0, NULL);
    vm_vm_run_cpu0();
    vm_vm_stop();
    fputs("vm: stopped\n", stderr);
    return 0;
}
