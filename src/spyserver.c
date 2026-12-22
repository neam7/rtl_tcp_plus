/* rtl_tcp_plus - the SpyServer protocol, served from a local rtl_tcp. BSD 3-Clause, see LICENSE.
 *
 * One client at a time. All fields are little endian. The client says HELLO, the server answers
 * DEVICE_INFO and CLIENT_SYNC, the client sends settings (format, frequency, decimation, gain,
 * streaming on) and IQ messages flow back. The IQ rate is the advertised maximum shifted right by
 * the decimation stage the client asked for.
 *
 * The dongle runs at one fixed rate (1.024 MS/s unless told otherwise) and stays where it is while the client moves around inside
 * it: the move is a software mixer. It is retuned only when the wanted signal gets near the edge. */
#include "spyserver.h"

#include "decimator.h"
#include "netio.h"
#include "nco.h"
#include "rtlsrc.h"

#include <arpa/inet.h>
#include <math.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PROTOCOL_VERSION ((2u << 24) | 1700u)
#define READ_BYTES 16384                 /* 8192 complex samples */
#define MAX_STAGES 7                     /* down to 16 kS/s */
/* All three follow the dongle's sample rate [cfg->dongle_rate]: the usable window is 39 % of it each side of
 * the centre, and the dongle is tuned 1/8 of it away from the signal so its DC spike stays out of the way. */
#define DEVICE_RTLSDR 3

enum { CMD_HELLO = 0, CMD_SET_SETTING = 2, CMD_PING = 3 };
enum { SET_STREAMING_MODE = 0, SET_STREAMING_ENABLED = 1, SET_GAIN = 2, SET_IQ_FORMAT = 100,
       SET_IQ_FREQUENCY = 101, SET_IQ_DECIMATION = 102, SET_IQ_DIGITAL_GAIN = 103 };
enum { MSG_DEVICE_INFO = 0, MSG_SYNC = 1, MSG_PONG = 2, MSG_UINT8_IQ = 100, MSG_INT16_IQ = 101 };
enum { STREAM_STATUS = 0, STREAM_IQ = 1 };
enum { FORMAT_UINT8 = 1, FORMAT_INT16 = 2 };

typedef struct msg {
    struct msg *next;
    size_t len;
    uint8_t data[];
} msg;

typedef struct {
    const spy_config *cfg;
    int fd;
    pthread_mutex_t send_mu; /* one writer on the socket at a time */
    pthread_mutex_t mu;      /* settings and the queue of IQ */
    pthread_cond_t cv;
    msg *head, *tail;
    size_t queued;
    unsigned long dropped;
    int closed;
    /* what the client asked for, under mu */
    int format, stages, digital_gain, gain_step, streaming;
    uint32_t iq_hz, hw_hz;
    int gain_dirty;
    int gain_count;          /* of the tuner, once rtl_tcp has said */
    volatile int stop;
    volatile int rtl_fd;
    uint32_t seq;
} session;

static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static void header(session *s, uint8_t *h, uint32_t type, uint32_t stream, uint32_t size) {
    put32(h, PROTOCOL_VERSION);
    put32(h + 4, type);
    put32(h + 8, stream);
    put32(h + 12, __atomic_fetch_add(&s->seq, 1, __ATOMIC_RELAXED));
    put32(h + 16, size);
}

static int send_control(session *s, uint32_t type, const uint32_t *words, int count) {
    uint8_t buf[20 + 12 * 4];
    header(s, buf, type, STREAM_STATUS, (uint32_t)count * 4);
    for (int i = 0; i < count; i++) put32(buf + 20 + 4 * i, words[i]);
    pthread_mutex_lock(&s->send_mu);
    int r = rtp_send_all(s->fd, buf, 20 + (size_t)count * 4);
    pthread_mutex_unlock(&s->send_mu);
    return r;
}

static int send_info(session *s) {
    uint32_t info[12] = {DEVICE_RTLSDR, 0, s->cfg->dongle_rate, s->cfg->dongle_rate, MAX_STAGES,
                         (uint32_t)(s->gain_count > 0 ? s->gain_count - 1 : 0), (uint32_t)(s->gain_count > 0 ? s->gain_count - 1 : 0),
                         s->cfg->min_hz, s->cfg->max_hz, 8, 0, 0};
    return send_control(s, MSG_DEVICE_INFO, info, 12);
}

static int send_sync(session *s) {
    pthread_mutex_lock(&s->mu);
    uint32_t sync[9] = {1, (uint32_t)(s->gain_step < 0 ? 0 : s->gain_step), s->hw_hz, s->iq_hz, s->iq_hz,
                        s->cfg->min_hz, s->cfg->max_hz, s->cfg->min_hz, s->cfg->max_hz};
    pthread_mutex_unlock(&s->mu);
    return send_control(s, MSG_SYNC, sync, 9);
}

/* ---- the queue of IQ between the stream thread and the writer ---- */

static void enqueue(session *s, msg *m, size_t limit) {
    pthread_mutex_lock(&s->mu);
    if (s->tail) s->tail->next = m; else s->head = m;
    s->tail = m;
    s->queued += m->len;
    /* A client that cannot keep up gets the newest data, not an ever longer delay. */
    while (s->queued > limit && s->head && s->head != s->tail) {
        msg *old = s->head;
        s->head = old->next;
        s->queued -= old->len;
        s->dropped++;
        free(old);
    }
    pthread_cond_signal(&s->cv);
    pthread_mutex_unlock(&s->mu);
}

static void *writer_main(void *arg) {
    session *s = arg;
    for (;;) {
        pthread_mutex_lock(&s->mu);
        while (!s->head && !s->closed) pthread_cond_wait(&s->cv, &s->mu);
        msg *m = s->head;
        if (m) {
            s->head = m->next;
            if (!s->head) s->tail = NULL;
            s->queued -= m->len;
        }
        pthread_mutex_unlock(&s->mu);
        if (!m) break;
        pthread_mutex_lock(&s->send_mu);
        int r = rtp_send_all(s->fd, m->data, m->len);
        pthread_mutex_unlock(&s->send_mu);
        free(m);
        if (r) { s->stop = 1; shutdown(s->fd, SHUT_RDWR); break; }
    }
    return NULL;
}

/* ---- the stream: dongle -> mixer -> decimator -> client ---- */

static void emit(session *s, const float *iq, size_t n, int format, int digital_gain, int out_rate) {
    size_t width = format == FORMAT_INT16 ? 2 : 1;
    size_t bytes = n * 2 * width;
    msg *m = malloc(sizeof *m + 20 + bytes);
    if (!m) return;
    m->next = NULL;
    m->len = 20 + bytes;
    /* With 16 bits there is room to spare, so no digital gain: it would only clip a strong signal. */
    int gain_db = format == FORMAT_INT16 ? 0 : digital_gain;
    header(s, m->data, (format == FORMAT_INT16 ? MSG_INT16_IQ : MSG_UINT8_IQ) | (uint32_t)gain_db << 16, STREAM_IQ, (uint32_t)bytes);
    uint8_t *out = m->data + 20;
    if (format == FORMAT_INT16) {
        for (size_t i = 0; i < n * 2; i++) {
            float v = iq[i] * 32768.0f;
            int16_t q = (int16_t)(v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : lrintf(v));
            out[2 * i] = (uint8_t)q;
            out[2 * i + 1] = (uint8_t)((uint16_t)q >> 8);
        }
    } else {
        float scale = 128.0f * powf(10.0f, (float)gain_db / 20.0f);
        for (size_t i = 0; i < n * 2; i++) {
            float v = iq[i] * scale + 128.0f;
            out[i] = (uint8_t)(v > 255.0f ? 255 : v < 0.0f ? 0 : lrintf(v));
        }
    }
    enqueue(s, m, (size_t)((double)out_rate * 4.0 * 0.3) + 65536);
}

/* Where to put the dongle so the signal at [iq] is inside its window and away from its DC spike. */
static uint32_t pick_hw(const spy_config *c, uint32_t iq) {
    uint32_t off = c->dongle_rate / 8;
    uint32_t hw = iq + off;
    if (hw > c->max_hz) hw = iq > off ? iq - off : iq;
    if (hw < c->min_hz) hw = c->min_hz;
    return hw;
}

static void apply_gain(const rtl_src *src, int step) {
    if (step < 0) {
        rtl_src_cmd(src, RTL_CMD_GAIN_MODE, 0);
        rtl_src_cmd(src, RTL_CMD_AGC_MODE, 1);
    } else {
        rtl_src_cmd(src, RTL_CMD_GAIN_MODE, 1);
        rtl_src_cmd(src, RTL_CMD_GAIN_INDEX, (uint32_t)step);
        rtl_src_cmd(src, RTL_CMD_AGC_MODE, 0);
    }
}

static void *stream_main(void *arg) {
    session *s = arg;
    const spy_config *cfg = s->cfg;
    rtl_src src;
    if (rtl_src_open(&src, cfg->rtl_host, cfg->rtl_port, 3000)) {
        fprintf(stderr, "cannot reach rtl_tcp at %s:%d\n", cfg->rtl_host, cfg->rtl_port);
        s->stop = 1;
        shutdown(s->fd, SHUT_RDWR);
        return NULL;
    }
    s->rtl_fd = src.fd;
    pthread_mutex_lock(&s->mu);
    if ((int)src.gain_count != s->gain_count)
        fprintf(stderr, "the tuner has %u gain steps, not the %d told to the client (use -G)\n", src.gain_count, s->gain_count);
    int gain_step = s->gain_step;
    s->gain_dirty = 0;
    pthread_mutex_unlock(&s->mu);
    const uint32_t IN_RATE = cfg->dongle_rate;
    const double WINDOW_HALF = 0.39 * IN_RATE;
    rtl_src_cmd(&src, RTL_CMD_SAMPLE_RATE, IN_RATE);
    rtl_src_cmd(&src, RTL_CMD_PPM, (uint32_t)cfg->ppm);
    apply_gain(&src, gain_step);

    rtp_nco nco;
    rtp_nco_init(&nco, IN_RATE);
    rtp_decim *dec = NULL;
    int cur_stages = -1, mute = 0;
    uint32_t hw = 0;
    double mixed_offset = 1e18;
    const size_t samples = READ_BYTES / 2;
    uint8_t *raw = malloc(READ_BYTES);
    float *iq = malloc(samples * 2 * sizeof(float));
    float *out = malloc(samples * 2 * sizeof(float));
    float *acc = malloc(samples * 2 * sizeof(float));
    size_t acc_n = 0;

    while (!s->stop && raw && iq && out && acc) {
        pthread_mutex_lock(&s->mu);
        int stages = s->stages, format = s->format, dgain = s->digital_gain;
        uint32_t want = s->iq_hz;
        int regain = s->gain_dirty, step = s->gain_step;
        s->gain_dirty = 0;
        pthread_mutex_unlock(&s->mu);

        if (regain) apply_gain(&src, step);
        if (stages != cur_stages) {
            rtp_decim_free(dec);
            dec = rtp_decim_new(stages, samples);
            cur_stages = stages;
            acc_n = 0;
            if (!dec) break;
        }
        int out_rate = IN_RATE >> stages;
        if (hw == 0 || fabs((double)want - (double)hw) + 0.4 * out_rate > WINDOW_HALF) {
            uint32_t next = pick_hw(cfg, want);
            if (next != hw) {
                hw = next;
                rtl_src_cmd(&src, RTL_CMD_FREQUENCY, hw);
                mute = (int)(0.16 * IN_RATE / samples) + 1;
                pthread_mutex_lock(&s->mu);
                s->hw_hz = hw;
                pthread_mutex_unlock(&s->mu);
                send_sync(s);
                fprintf(stderr, "dongle tuned to %u Hz for a signal at %u Hz\n", hw, want);
            }
        }
        double offset = (double)want - (double)hw;
        if (offset != mixed_offset) { rtp_nco_set_freq(&nco, offset); mixed_offset = offset; }

        if (rtl_src_read(&src, raw, READ_BYTES)) {
            if (!s->stop) fprintf(stderr, "rtl_tcp stopped sending\n");
            break;
        }
        if (mute > 0) { mute--; continue; }
        rtp_u8_to_float(raw, iq, samples * 2);
        rtp_nco_mix(&nco, iq, samples);
        size_t n = rtp_decim_process(dec, iq, samples, out);
        if (acc_n + n > samples) acc_n = 0; /* cannot happen with these sizes; never overrun */
        memcpy(acc + 2 * acc_n, out, n * 2 * sizeof(float));
        acc_n += n;
        size_t target = (size_t)(out_rate / 50) < 64 ? 64 : (size_t)(out_rate / 50);
        if (acc_n >= target || (uint32_t)out_rate >= IN_RATE) {
            emit(s, acc, acc_n, format, dgain, out_rate);
            acc_n = 0;
        }
    }
    free(raw); free(iq); free(out); free(acc);
    rtp_decim_free(dec);
    s->rtl_fd = -1;
    rtl_src_close(&src);
    if (!s->stop) { s->stop = 1; shutdown(s->fd, SHUT_RDWR); }
    return NULL;
}

/* ---- one client ---- */

static void setting(session *s, uint32_t what, uint32_t value, pthread_t *stream, int *stream_on) {
    int moved = 0;
    pthread_mutex_lock(&s->mu);
    switch (what) {
    case SET_IQ_FORMAT: s->format = value == FORMAT_UINT8 ? FORMAT_UINT8 : FORMAT_INT16; break;
    case SET_IQ_FREQUENCY:
        if (value >= s->cfg->min_hz && value <= s->cfg->max_hz && value != s->iq_hz) { s->iq_hz = value; moved = 1; }
        break;
    case SET_IQ_DECIMATION: s->stages = value > MAX_STAGES ? MAX_STAGES : (int)value; break;
    case SET_IQ_DIGITAL_GAIN: s->digital_gain = value > 48 ? 48 : (int)value; break;
    case SET_GAIN:
        if (s->gain_count == 0 || (int)value < s->gain_count) { s->gain_step = (int)value; s->gain_dirty = 1; moved = 1; }
        break;
    case SET_STREAMING_ENABLED: s->streaming = value != 0; break;
    default: break;
    }
    int start = s->streaming && !*stream_on;
    pthread_mutex_unlock(&s->mu);
    if (start && pthread_create(stream, NULL, stream_main, s) == 0) *stream_on = 1;
    if (moved) send_sync(s);
}

static void serve(const spy_config *cfg, int fd) {
    session *s = calloc(1, sizeof *s);
    if (!s) { close(fd); return; }
    s->cfg = cfg;
    s->fd = fd;
    s->rtl_fd = -1;
    s->format = FORMAT_INT16;
    s->stages = 3;
    s->digital_gain = 0;
    s->gain_step = cfg->gain;
    s->gain_count = cfg->gain_steps;
    s->iq_hz = cfg->initial_hz;
    pthread_mutex_init(&s->send_mu, NULL);
    pthread_mutex_init(&s->mu, NULL);
    pthread_cond_init(&s->cv, NULL);
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);

    pthread_t writer, stream;
    int stream_on = 0;
    pthread_create(&writer, NULL, writer_main, s);

    uint8_t cmd[8];
    int hello = 0;
    while (!s->stop && !rtp_read_full(fd, cmd, 8)) {
        uint32_t type = get32(cmd), size = get32(cmd + 4);
        if (size > (1u << 20)) break;
        uint8_t *body = malloc(size ? size : 1);
        if (!body || (size && rtp_read_full(fd, body, size))) { free(body); break; }
        if (type == CMD_HELLO) {
            hello = 1;
            fprintf(stderr, "client connected: %.*s\n", (int)(size > 4 ? size - 4 : 0), size > 4 ? (char *)body + 4 : "");
            if (send_info(s) || send_sync(s)) { free(body); break; }
        } else if (!hello) {
            free(body);
            break; /* not a SpyServer client */
        } else if (type == CMD_PING) {
            send_control(s, MSG_PONG, NULL, 0);
        } else if (type == CMD_SET_SETTING && size >= 8) {
            setting(s, get32(body), get32(body + 4), &stream, &stream_on);
        }
        free(body);
    }

    s->stop = 1;
    int rfd = s->rtl_fd;
    if (rfd >= 0) shutdown(rfd, SHUT_RDWR);
    if (stream_on) pthread_join(stream, NULL);
    pthread_mutex_lock(&s->mu);
    s->closed = 1;
    pthread_cond_broadcast(&s->cv);
    pthread_mutex_unlock(&s->mu);
    shutdown(fd, SHUT_RDWR);
    pthread_join(writer, NULL);
    fprintf(stderr, "client gone (%lu blocks dropped)\n", s->dropped);
    close(fd);
    while (s->head) { msg *m = s->head; s->head = m->next; free(m); }
    free(s);
}

int spy_serve(const spy_config *cfg, volatile int *stop) {
    int ls = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons((uint16_t)cfg->port);
    if (bind(ls, (struct sockaddr *)&a, sizeof a) || listen(ls, 1)) { close(ls); return -1; }
    fprintf(stderr, "listening on port %d, dongle through rtl_tcp at %s:%d\n", cfg->port, cfg->rtl_host, cfg->rtl_port);
    while (!*stop) {
        int fd = accept(ls, NULL, NULL);
        if (fd < 0) { if (errno == EINTR) continue; break; }
        serve(cfg, fd);
    }
    close(ls);
    return 0;
}
