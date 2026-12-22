/* rtl_tcp_plus - the dongle, through a local rtl_tcp. BSD 3-Clause, see LICENSE. */
#include "rtlsrc.h"

#include "netio.h"

#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>

static int connect_timeout(const char *host, int port, int timeout_ms) {
    struct addrinfo hints, *res, *ai;
    memset(&hints, 0, sizeof hints);
    hints.ai_socktype = SOCK_STREAM;
    char service[16];
    snprintf(service, sizeof service, "%d", port);
    if (getaddrinfo(host, service, &hints, &res)) return -1;
    int fd = -1;
    for (ai = res; ai; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) continue;
        int flags = fcntl(fd, F_GETFL);
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        int r = connect(fd, ai->ai_addr, ai->ai_addrlen);
        if (r < 0 && errno == EINPROGRESS) {
            struct pollfd p = {fd, POLLOUT, 0};
            int err = 0;
            socklen_t len = sizeof err;
            r = (poll(&p, 1, timeout_ms) == 1 && getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0) ? 0 : -1;
        }
        fcntl(fd, F_SETFL, flags);
        if (r == 0) break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    return fd;
}

int rtl_src_open(rtl_src *s, const char *host, int port, int timeout_ms) {
    int fd = connect_timeout(host, port, timeout_ms);
    if (fd < 0) return -1;
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    struct timeval tv = {5, 0}; /* a dongle that stops sending is a lost link */
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    uint8_t hello[12];
    if (rtp_read_full(fd, hello, sizeof hello) || memcmp(hello, "RTL0", 4)) {
        close(fd);
        return -1;
    }
    s->fd = fd;
    s->tuner = (uint32_t)hello[4] << 24 | hello[5] << 16 | hello[6] << 8 | hello[7];
    s->gain_count = (uint32_t)hello[8] << 24 | hello[9] << 16 | hello[10] << 8 | hello[11];
    return 0;
}

void rtl_src_close(rtl_src *s) {
    if (s->fd >= 0) close(s->fd);
    s->fd = -1;
}

int rtl_src_cmd(const rtl_src *s, uint8_t cmd, uint32_t value) {
    uint8_t b[5] = {cmd, (uint8_t)(value >> 24), (uint8_t)(value >> 16), (uint8_t)(value >> 8), (uint8_t)value};
    return rtp_send_all(s->fd, b, sizeof b);
}

int rtl_src_read(const rtl_src *s, void *buf, size_t n) { return rtp_read_full(s->fd, buf, n); }
