/* rtl_tcp_plus - the SpyServer protocol, served from a local rtl_tcp. BSD 3-Clause, see LICENSE. */
#ifndef RTP_SPYSERVER_H
#define RTP_SPYSERVER_H

#include <stdint.h>

typedef struct {
    int port;              /* where SpyServer clients connect */
    const char *rtl_host;  /* the rtl_tcp that has the dongle */
    int rtl_port;
    int gain;              /* -1 automatic, or a gain step */
    uint32_t dongle_rate;  /* what the dongle runs at: 1024000 gives clearly cleaner FM than 2048000 (see README) */
    int gain_steps;        /* how many the tuner has: told to clients before rtl_tcp is reached (R820T and R828D: 29) */
    int ppm;
    uint32_t initial_hz;   /* where to start until a client asks */
    uint32_t min_hz, max_hz;
} spy_config;

/* Listens and serves one client at a time until [*stop] becomes non zero. Returns 0, or -1 if the
 * port cannot be opened. */
int spy_serve(const spy_config *cfg, volatile int *stop);

#endif
