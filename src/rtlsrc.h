/* rtl_tcp_plus - the dongle, through a local rtl_tcp. BSD 3-Clause, see LICENSE. */
#ifndef RTP_RTLSRC_H
#define RTP_RTLSRC_H

#include <stddef.h>
#include <stdint.h>

/* rtl_tcp commands: a byte and a big endian 32 bit value. */
#define RTL_CMD_FREQUENCY 0x01
#define RTL_CMD_SAMPLE_RATE 0x02
#define RTL_CMD_GAIN_MODE 0x03   /* 1 = manual */
#define RTL_CMD_PPM 0x05
#define RTL_CMD_AGC_MODE 0x08
#define RTL_CMD_GAIN_INDEX 0x0d
#define RTL_CMD_BIAS_TEE 0x0e

typedef struct {
    int fd;
    uint32_t tuner;      /* tuner type rtl_tcp says in its hello */
    uint32_t gain_count; /* how many gain steps the tuner has */
} rtl_src;

/* 0 on success. Waits at most [timeout_ms] to connect and reads rtl_tcp's 12 byte hello. */
int rtl_src_open(rtl_src *s, const char *host, int port, int timeout_ms);
void rtl_src_close(rtl_src *s);
int rtl_src_cmd(const rtl_src *s, uint8_t cmd, uint32_t value);
/* Exactly [n] bytes, or -1. */
int rtl_src_read(const rtl_src *s, void *buf, size_t n);

#endif
