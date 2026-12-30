#include <stdio.h>
#include <string.h>

#include "args.h"

static void uart_stdout(void *opaque, uint8_t c) {
    (void)opaque;
    fputc(c, stdout);
    fflush(stdout);
}

int hv_winvm_main(int argc, char **argv) {
    HvWinVmConfig cfg;
    char err[512] = {0};
    if (hv_args_parse(argc, argv, &cfg, err, sizeof err) != 0 ||
        hv_winvm_create(&cfg, err, sizeof err) != 0) {
        fputs("vm: ", stderr);
        fputs(err, stderr);
        fputc('\n', stderr);
        return 1;
    }
    hv_winvm_board()->uart->output = uart_stdout;
    hv_winvm_start(0, NULL);
    hv_winvm_run_cpu0();
    hv_winvm_stop();
    fputs("vm: stopped\n", stderr);
    return 0;
}
