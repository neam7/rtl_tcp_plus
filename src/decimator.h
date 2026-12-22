/* rtl_tcp_plus - cascade of half-band decimate-by-2 stages for complex IQ.
 * BSD 3-Clause, see LICENSE. */
#ifndef RTP_DECIMATOR_H
#define RTP_DECIMATOR_H

#include <stddef.h>
#include <stdint.h>

#define RTP_MAX_STAGES 8

/* IQ is always interleaved float: I0 Q0 I1 Q1 ... and "n" counts complex samples. */
typedef struct rtp_decim rtp_decim;

/* [stages] divide-by-2 steps (0 = pass through, output rate = input rate / 2^stages).
 * [max_block] is the largest block rtp_decim_process takes in one internal pass; longer inputs
 * are split. Returns NULL on a bad argument or if memory runs out. */
rtp_decim *rtp_decim_new(int stages, size_t max_block);
void rtp_decim_free(rtp_decim *d);

/* Most complex samples rtp_decim_process can write for [n_in] input samples. */
size_t rtp_decim_max_out(const rtp_decim *d, size_t n_in);

/* Returns the number of complex samples written to [out]. The filter keeps its state between
 * calls, so any block size gives the same stream. */
size_t rtp_decim_process(rtp_decim *d, const float *in, size_t n_in, float *out);

/* Unsigned 8-bit IQ as the RTL-SDR gives it, to float in about [-1, 1). */
void rtp_u8_to_float(const uint8_t *in, float *out, size_t count);

#endif
