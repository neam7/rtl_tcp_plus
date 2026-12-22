/* rtl_tcp_plus - software tuner: moves a signal inside the captured band down to 0 Hz.
 * BSD 3-Clause, see LICENSE. */
#ifndef RTP_NCO_H
#define RTP_NCO_H

#include <stddef.h>

typedef struct {
    double rate;  /* sample rate in Hz */
    double phase; /* radians, kept in [0, 2 pi) */
    double step;  /* radians per sample */
} rtp_nco;

void rtp_nco_init(rtp_nco *n, double rate_hz);

/* A signal at +[freq_hz] (negative allowed) ends up at 0 Hz. The phase carries on, so retuning
 * while a stream runs does not click. */
void rtp_nco_set_freq(rtp_nco *n, double freq_hz);

/* In place, interleaved float IQ, [count] complex samples. */
void rtp_nco_mix(rtp_nco *n, float *iq, size_t count);

#endif
