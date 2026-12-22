/* rtl_tcp_plus - SpyServer for an RTL-SDR, through a local rtl_tcp. BSD 3-Clause, see LICENSE. */
#include "spyserver.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static volatile int stop;
static void on_signal(int sig) { (void)sig; stop = 1; }

static void usage(const char *me) {
    fprintf(stderr,
            "usage: %s [options]\n"
            "  -p port     where SpyServer clients connect (default 5555)\n"
            "  -H host     host of the rtl_tcp that has the dongle (default 127.0.0.1)\n"
            "  -P port     its port (default 1234)\n"
            "  -g step     fixed tuner gain step; automatic when left out\n"
            "  -r rate     sample rate the dongle runs at, 225001 to 2400000 (default 1024000; 2048000 gives a wider\n"
            "              window but lets in more of the strong stations around and sounds worse on FM)\n"
            "  -G steps    how many gain steps the tuner has (default 29: R820T, R828D)\n"
            "  -c ppm      frequency correction (default 0)\n"
            "  -f hz       frequency to start on (default 98000000)\n"
            "  -m hz -M hz lowest and highest tunable frequency (default 500000 to 1766000000)\n",
            me);
}

int main(int argc, char **argv) {
    spy_config cfg = {5555, "127.0.0.1", 1234, -1, 1024000u, 29, 0, 98000000u, 500000u, 1766000000u};
    int c;
    while ((c = getopt(argc, argv, "p:H:P:r:g:G:c:f:m:M:h")) != -1) {
        switch (c) {
        case 'p': cfg.port = atoi(optarg); break;
        case 'H': cfg.rtl_host = optarg; break;
        case 'P': cfg.rtl_port = atoi(optarg); break;
        case 'g': cfg.gain = atoi(optarg); break;
        case 'r': cfg.dongle_rate = (uint32_t)atol(optarg); break;
        case 'G': cfg.gain_steps = atoi(optarg); break;
        case 'c': cfg.ppm = atoi(optarg); break;
        case 'f': cfg.initial_hz = (uint32_t)strtoul(optarg, NULL, 10); break;
        case 'm': cfg.min_hz = (uint32_t)strtoul(optarg, NULL, 10); break;
        case 'M': cfg.max_hz = (uint32_t)strtoul(optarg, NULL, 10); break;
        default: usage(argv[0]); return c == 'h' ? 0 : 2;
        }
    }
    if (cfg.dongle_rate < 225001 || cfg.dongle_rate > 2400000) {
        fprintf(stderr, "-r: the RTL2832 runs from 225001 to 2400000 samples per second\n");
        return 2;
    }
    signal(SIGPIPE, SIG_IGN);
    struct sigaction sa = {0};
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    if (spy_serve(&cfg, &stop)) {
        fprintf(stderr, "cannot listen on port %d\n", cfg.port);
        return 1;
    }
    return 0;
}
