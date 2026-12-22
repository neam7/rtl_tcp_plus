/* rtl_tcp_plus - cascade of half-band decimate-by-2 stages. BSD 3-Clause, see LICENSE.
 *
 * Each stage is a 51-tap half-band FIR (Kaiser window, about 80 dB of stop-band), then drops every
 * other sample. Its pass-band is flat up to 0.2 of the stage's input rate, that is 80 % of the
 * output Nyquist band, and everything from 0.3 of the input rate up is rejected before it can
 * fold into that band. A half-band filter has zeros at every even tap, so a stage costs 13
 * multiplications per output sample and component, not 51. */
#include "decimator.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define HALF 25                 /* taps on each side of the centre: 51 in all */
#define ODD_TAPS ((HALF + 1) / 2) /* the non-zero ones on each side: offsets 1, 3, ... 25 */
#define STOPBAND_DB 80.0

typedef struct {
    float *buf;   /* history, then new input, interleaved */
    size_t len;   /* complex samples in buf */
    size_t cap;
    size_t centre; /* index of the next output sample's centre */
} stage;

struct rtp_decim {
    int stages;
    size_t max_block;
    float centre_tap;
    float odd[ODD_TAPS];
    stage st[RTP_MAX_STAGES];
    float *scratch[2];
};

static double bessel_i0(double x) {
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 60; k++) {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
        if (term < 1e-16 * sum) break;
    }
    return sum;
}

static void design(float *centre, float *odd) {
    const double beta = 0.1102 * (STOPBAND_DB - 8.7);
    double taps[ODD_TAPS];
    double sum = 0.5;
    for (int j = 0; j < ODD_TAPS; j++) {
        int k = 2 * j + 1;
        double ideal = ((k / 2) % 2 == 0 ? 1.0 : -1.0) / (M_PI * k);
        double r = (double)k / HALF;
        double window = bessel_i0(beta * sqrt(1.0 - r * r)) / bessel_i0(beta);
        taps[j] = ideal * window;
        sum += 2.0 * taps[j];
    }
    *centre = (float)(0.5 / sum);
    for (int j = 0; j < ODD_TAPS; j++) odd[j] = (float)(taps[j] / sum);
}

rtp_decim *rtp_decim_new(int stages, size_t max_block) {
    if (stages < 0 || stages > RTP_MAX_STAGES || max_block < 2) return NULL;
    rtp_decim *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->stages = stages;
    d->max_block = max_block;
    design(&d->centre_tap, d->odd);
    size_t cap = 2 * HALF + max_block + 8;
    for (int i = 0; i < stages; i++) {
        d->st[i].buf = calloc(cap * 2, sizeof(float));
        d->st[i].cap = cap;
        d->st[i].len = HALF; /* zeros ahead of the first sample */
        d->st[i].centre = HALF;
        if (!d->st[i].buf) { rtp_decim_free(d); return NULL; }
    }
    for (int i = 0; i < 2; i++) {
        d->scratch[i] = malloc((max_block / 2 + 8) * 2 * sizeof(float));
        if (!d->scratch[i]) { rtp_decim_free(d); return NULL; }
    }
    return d;
}

void rtp_decim_free(rtp_decim *d) {
    if (!d) return;
    for (int i = 0; i < RTP_MAX_STAGES; i++) free(d->st[i].buf);
    free(d->scratch[0]);
    free(d->scratch[1]);
    free(d);
}

size_t rtp_decim_max_out(const rtp_decim *d, size_t n_in) {
    size_t blocks = (n_in + d->max_block - 1) / d->max_block;
    return (n_in >> d->stages) + (size_t)(d->stages + 2) * (blocks ? blocks : 1);
}

static size_t run_stage(const rtp_decim *d, stage *s, const float *in, size_t n, float *out) {
    memcpy(s->buf + 2 * s->len, in, n * 2 * sizeof(float));
    s->len += n;
    size_t produced = 0;
    while (s->centre + HALF < s->len) {
        const float *p = s->buf + 2 * s->centre;
        float re = d->centre_tap * p[0], im = d->centre_tap * p[1];
        for (int j = 0; j < ODD_TAPS; j++) {
            int k = 2 * (2 * j + 1);
            re += d->odd[j] * (p[-k] + p[k]);
            im += d->odd[j] * (p[-k + 1] + p[k + 1]);
        }
        out[2 * produced] = re;
        out[2 * produced + 1] = im;
        produced++;
        s->centre += 2;
    }
    size_t drop = s->centre - HALF;
    memmove(s->buf, s->buf + 2 * drop, (s->len - drop) * 2 * sizeof(float));
    s->len -= drop;
    s->centre = HALF;
    return produced;
}

size_t rtp_decim_process(rtp_decim *d, const float *in, size_t n_in, float *out) {
    size_t total = 0;
    for (size_t done = 0; done < n_in;) {
        size_t n = n_in - done < d->max_block ? n_in - done : d->max_block;
        const float *src = in + 2 * done;
        size_t count = n;
        if (d->stages == 0) {
            memcpy(out + 2 * total, src, n * 2 * sizeof(float));
        } else {
            for (int i = 0; i < d->stages; i++) {
                float *dst = i == d->stages - 1 ? out + 2 * total : d->scratch[i & 1];
                count = run_stage(d, &d->st[i], src, count, dst);
                src = dst;
            }
        }
        total += count;
        done += n;
    }
    return total;
}

void rtp_u8_to_float(const uint8_t *in, float *out, size_t count) {
    for (size_t i = 0; i < count; i++) out[i] = ((float)in[i] - 127.5f) * (1.0f / 127.5f);
}
