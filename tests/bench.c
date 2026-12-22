/* rtl_tcp_plus - how much CPU the tuner and the decimator take. BSD 3-Clause, see LICENSE. */
#include "../src/decimator.h"
#include "../src/nco.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

int main(void) {
    const size_t block = 8192, blocks = 2500;            /* 20.48 M samples: 10 s of 2.048 MS/s */
    uint8_t *raw = malloc(block * 2);
    float *iq = malloc(block * 2 * sizeof(float)), *out = malloc(block * 2 * sizeof(float));
    for (size_t i = 0; i < block * 2; i++) raw[i] = (uint8_t)(rand() & 0xff);
    for (int stages = 1; stages <= 4; stages += 1) {
        rtp_decim *d = rtp_decim_new(stages, block);
        rtp_nco nco;
        rtp_nco_init(&nco, 2048000.0);
        rtp_nco_set_freq(&nco, 123456.0);
        clock_t t0 = clock();
        size_t made = 0;
        for (size_t b = 0; b < blocks; b++) {
            rtp_u8_to_float(raw, iq, block * 2);
            rtp_nco_mix(&nco, iq, block);
            made += rtp_decim_process(d, iq, block, out);
        }
        double secs = (double)(clock() - t0) / CLOCKS_PER_SEC;
        printf("%d stages (%7.0f S/s out): %.2f s of CPU for 10 s of signal = %.1f %% of one core\n",
               stages, 2048000.0 / (1 << stages), secs, secs * 10.0);
        rtp_decim_free(d);
        (void)made;
    }
    return 0;
}
