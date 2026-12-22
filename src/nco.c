/* rtl_tcp_plus - software tuner. BSD 3-Clause, see LICENSE. */
#include "nco.h"

#include <math.h>

#define BLOCK 256 /* the phasor is rebuilt exactly this often, so its rounding error cannot build up */

void rtp_nco_init(rtp_nco *n, double rate_hz) {
    n->rate = rate_hz;
    n->phase = 0.0;
    n->step = 0.0;
}

void rtp_nco_set_freq(rtp_nco *n, double freq_hz) {
    n->step = 2.0 * M_PI * freq_hz / n->rate;
}

void rtp_nco_mix(rtp_nco *n, float *iq, size_t count) {
    const double wr = cos(n->step), wi = -sin(n->step);
    for (size_t done = 0; done < count;) {
        size_t len = count - done < BLOCK ? count - done : BLOCK;
        double pr = cos(n->phase), pi = -sin(n->phase);
        float *z = iq + 2 * done;
        for (size_t k = 0; k < len; k++) {
            double re = z[2 * k], im = z[2 * k + 1];
            z[2 * k] = (float)(re * pr - im * pi);
            z[2 * k + 1] = (float)(re * pi + im * pr);
            double next = pr * wr - pi * wi;
            pi = pr * wi + pi * wr;
            pr = next;
        }
        n->phase = fmod(n->phase + n->step * (double)len, 2.0 * M_PI);
        if (n->phase < 0) n->phase += 2.0 * M_PI;
        done += len;
    }
}
