/* rtl_tcp_plus - checks of the decimator and the software tuner. BSD 3-Clause, see LICENSE. */
#include "../src/decimator.h"
#include "../src/nco.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define RATE 2048000.0

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* Adds a complex tone of the given amplitude to [iq]. */
static void add_tone(float *iq, size_t n, double f, double amp, double fs) {
    for (size_t k = 0; k < n; k++) {
        double ph = 2.0 * M_PI * f * (double)k / fs;
        iq[2 * k] += (float)(amp * cos(ph));
        iq[2 * k + 1] += (float)(amp * sin(ph));
    }
}

/* Magnitude of the component at [f] Hz. */
static double tone_mag(const float *iq, size_t n, double f, double fs) {
    double re = 0, im = 0;
    for (size_t k = 0; k < n; k++) {
        double ph = -2.0 * M_PI * f * (double)k / fs;
        double c = cos(ph), s = sin(ph);
        re += iq[2 * k] * c - iq[2 * k + 1] * s;
        im += iq[2 * k] * s + iq[2 * k + 1] * c;
    }
    return sqrt(re * re + im * im) / (double)n;
}

static double db(double x) { return 20.0 * log10(x + 1e-30); }

/* Runs [in] through a decimator in blocks of [block] and returns the output count. */
static size_t decimate(int stages, const float *in, size_t n, size_t block, float *out) {
    rtp_decim *d = rtp_decim_new(stages, 4096);
    size_t total = 0;
    for (size_t at = 0; at < n; at += block) {
        size_t len = n - at < block ? n - at : block;
        total += rtp_decim_process(d, in + 2 * at, len, out + 2 * total);
    }
    rtp_decim_free(d);
    return total;
}

/* Level of a tone at the output, after the start-up transient, relative to its input amplitude. */
static double through(int stages, double f_in, double amp) {
    const size_t n = 1 << 18;
    float *in = calloc(n * 2, sizeof(float));
    float *out = calloc(n * 2, sizeof(float));
    add_tone(in, n, f_in, amp, RATE);
    size_t m = decimate(stages, in, n, 997, out);
    double fs_out = RATE / (double)(1 << stages);
    double f_out = fmod(f_in + fs_out / 2.0, fs_out);
    if (f_out < 0) f_out += fs_out;
    f_out -= fs_out / 2.0;
    size_t skip = 2000;
    double mag = tone_mag(out + 2 * skip, m - skip, f_out, fs_out);
    free(in);
    free(out);
    return mag / amp;
}

static void test_passband_and_rejection(void) {
    /* 256 kS/s out. 90 kHz is inside the flat part (0.4 of the output rate = 102 kHz). */
    double pass = through(3, 90e3, 1.0);
    CHECK(fabs(db(pass)) < 0.1, "pass-band tone changed by %.3f dB", db(pass));

    /* These land inside +-90 kHz of the output once they fold. */
    double near = through(3, 170e3, 1.0);   /* folds to -86 kHz */
    double far = through(3, 600e3, 1.0);    /* folds to 88 kHz */
    double far2 = through(3, -800e3, 1.0);
    printf("  256 kS/s: pass-band %.3f dB, alias at 170 kHz %.1f dB, 600 kHz %.1f dB, -800 kHz %.1f dB\n",
           db(pass), db(near), db(far), db(far2));
    CHECK(db(near) < -70, "170 kHz alias only %.1f dB down", db(near));
    CHECK(db(far) < -70, "600 kHz alias only %.1f dB down", db(far));
    CHECK(db(far2) < -70, "-800 kHz alias only %.1f dB down", db(far2));

    /* 1 stage: 1.024 MS/s. */
    double p1 = through(1, 400e3, 1.0);
    double a1 = through(1, 650e3, 1.0);    /* folds to -374 kHz */
    printf("  1.024 MS/s: pass-band %.3f dB, alias at 650 kHz %.1f dB\n", db(p1), db(a1));
    CHECK(fabs(db(p1)) < 0.1, "1-stage pass-band changed by %.3f dB", db(p1));
    CHECK(db(a1) < -70, "1-stage alias only %.1f dB down", db(a1));
}

static void test_block_size_does_not_matter(void) {
    const size_t n = 50000;
    float *in = calloc(n * 2, sizeof(float));
    float *a = calloc(n * 2, sizeof(float));
    float *b = calloc(n * 2, sizeof(float));
    add_tone(in, n, 33e3, 0.7, RATE);
    add_tone(in, n, -250e3, 0.3, RATE);
    size_t ma = decimate(3, in, n, n, a);
    size_t mb = decimate(3, in, n, 777, b);
    double worst = 0;
    for (size_t i = 0; i < 2 * (ma < mb ? ma : mb); i++) worst = fmax(worst, fabs(a[i] - b[i]));
    CHECK(ma == mb, "output counts differ: %zu vs %zu", ma, mb);
    CHECK(worst < 1e-6, "blocks of different size change the output by %g", worst);
    free(in); free(a); free(b);
}

static void test_pass_through_and_converter(void) {
    float in[8] = {1, 2, 3, 4, 5, 6, 7, 8}, out[8];
    rtp_decim *d = rtp_decim_new(0, 64);
    CHECK(rtp_decim_process(d, in, 4, out) == 4, "pass through changed the count");
    for (int i = 0; i < 8; i++) CHECK(out[i] == in[i], "pass through changed sample %d", i);
    rtp_decim_free(d);
    const uint8_t raw[3] = {0, 255, 128};
    float f[3];
    rtp_u8_to_float(raw, f, 3);
    CHECK(f[0] < -0.99f && f[1] > 0.99f && fabsf(f[2]) < 0.01f, "u8 to float: %f %f %f", f[0], f[1], f[2]);
    CHECK(rtp_decim_new(9, 64) == NULL, "9 stages should be refused");
}

static void test_nco(void) {
    const size_t n = 10000;
    float *z = calloc(n * 2, sizeof(float));
    add_tone(z, n, 100e3, 1.0, RATE);
    rtp_nco nco;
    rtp_nco_init(&nco, RATE);
    rtp_nco_set_freq(&nco, 100e3);
    for (size_t at = 0; at < n; at += 301) rtp_nco_mix(&nco, z + 2 * at, n - at < 301 ? n - at : 301);
    double worst = 0;
    for (size_t k = 0; k < n; k++) worst = fmax(worst, fmax(fabs(z[2 * k] - 1.0), fabs(z[2 * k + 1])));
    CHECK(worst < 1e-4, "a tuned tone is not at DC, worst error %g", worst);
    free(z);
}

/* The whole path: a wanted signal 500 kHz off the centre and a strong neighbour 170 kHz away from
 * it, tuned in software and cut to 256 kS/s. */
static void test_tune_then_decimate(void) {
    const size_t n = 1 << 18;
    float *in = calloc(n * 2, sizeof(float));
    float *out = calloc(n * 2, sizeof(float));
    add_tone(in, n, 500e3, 0.1, RATE);
    add_tone(in, n, 670e3, 0.9, RATE);    /* 20 dB stronger */
    rtp_nco nco;
    rtp_nco_init(&nco, RATE);
    rtp_nco_set_freq(&nco, 500e3);
    for (size_t at = 0; at < n; at += 4096) rtp_nco_mix(&nco, in + 2 * at, 4096);
    size_t m = decimate(3, in, n, 4096, out);
    size_t skip = 2000;
    double wanted = tone_mag(out + 2 * skip, m - skip, 0.0, RATE / 8);
    double alias = tone_mag(out + 2 * skip, m - skip, -86e3, RATE / 8); /* where the neighbour folds */
    printf("  tuned: wanted %.3f (expect 0.100), neighbour's alias %.1f dB under it\n", wanted, db(alias / wanted));
    CHECK(fabs(db(wanted / 0.1)) < 0.2, "wanted signal off by %.2f dB", db(wanted / 0.1));
    CHECK(db(alias / wanted) < -50, "neighbour only %.1f dB under the wanted signal", db(alias / wanted));
    free(in); free(out);
}

int main(void) {
    test_passband_and_rejection();
    test_block_size_does_not_matter();
    test_pass_through_and_converter();
    test_nco();
    test_tune_then_decimate();
    printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures != 0;
}
