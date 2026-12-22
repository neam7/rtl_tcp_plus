# rtl_tcp_plus

A streaming server for the RTL-SDR (including the RTL-SDR Blog V4 on HF) that sends a **narrow,
already filtered slice** of the band instead of all the raw IQ, the way SpyServer does. The goal is a
remote receiver that stays smooth over Wi-Fi and reaches every band the dongle can, for
[DX Pocket](../DXPocket) and any other SpyServer client.

License: BSD 3-Clause (see `LICENSE`). Written from scratch; no code from other projects is used.

## Why

`rtl_tcp` sends every sample the dongle makes: 3.8 Mbit/s at 240 kHz and 15 Mbit/s for wide FM. Over
a Wi-Fi link that stalls for a second the stream arrives late and the waterfall crawls. A server
that filters and decimates next to the dongle sends 5 to 20 times less, and can retune inside the
captured band (about 800 kHz at the default rate) without touching the hardware.

## Design

```
RTL-SDR --USB--> rtl_tcp (RTL-SDR Blog build, unchanged, GPL)
                   | localhost, 1.024 MS/s (-r), 8-bit IQ
                   v
              rtl_tcp_plus (BSD-3)  --Wi-Fi-->  SpyServer clients
                 u8 -> float
                 software tuner (NCO)        src/nco.c
                 half-band decimators        src/decimator.c
```

`rtl_tcp` stays a separate program on purpose: it carries the GPL `librtlsdr`, and talking to it over
a socket keeps this code under its own licence. HF on the V4 works because the Blog build of
`rtl_tcp` drives the up-converter.

## Status

| Piece | State |
|---|---|
| Half-band decimator cascade (1 to 8 stages of divide by 2) | done, measured |
| Software tuner (NCO) | done |
| Reading `rtl_tcp` over localhost | done, tested against a fake `rtl_tcp` |
| SpyServer protocol: hello, device info, sync, ping, settings, 8 and 16 bit IQ | done, tested with a test client and with DX Pocket |
| Gain step, fixed or automatic, forwarded to `rtl_tcp` | done; uses rtl_tcp's `set tuner gain by index` command (0x0d), seen working on the Blog build of `rtl_tcp` (level rises about 20 dB from step 0 to 28 on 40 m) |
| ppm (`-c`) | forwarded at start |
| Bias tee, several clients, a wide FFT for the waterfall | not done |
| Real RTL-SDR Blog V4, from another machine on the LAN (2026-12-22) | works: FM, 40 m, WWV 10 MHz (carrier at +8 Hz), 20 m; steady 256 kS/s with pauses of at most 90 ms |
| Running on an ARM64 Linux board, CPU use there | not measured |

## Run

    rtl_tcp -a 127.0.0.1 -p 1234             # the RTL-SDR Blog build, so HF works on a V4
    build/rtl_tcp_plus -p 5555               # SpyServer clients connect here

`-h` lists the options. `-r` sets the rate the dongle runs at: **1.024 MS/s by default**. With the
dongle at 2.048 MS/s the tuner lets about 2 MHz through, so strong stations around the one you listen
to overload it. Measured on a weak local FM station next to a strong one (RTL-SDR Blog V4, three runs each):

| Dongle rate | Envelope dips | Std. deviation of the FM signal |
|---|---|---|
| 2.048 MS/s | 6.9 to 7.1 % | 82 kHz (mostly noise) |
| 1.024 MS/s | 2.3 to 2.4 % | 39 kHz |

The cost of the lower rate is a window of about 800 kHz instead of 1.6 MHz before the dongle is retuned,
which is fine for HF and ham bands. One client at a time; a second one waits until the first leaves. The dongle
is only opened while a client is streaming.

## Build and test

    make           # build/rtl_tcp_plus
    sudo make install   # /usr/local/bin/rtl_tcp_plus (PREFIX=... to change it)
    make test      # unit tests of the filter and the tuner
    make bench     # CPU cost of the signal path
    python3 tests/spy_test.py [dongle rate]   # whole chain against a fake rtl_tcp (needs python3 and numpy)

`contrib/rtl-tcp-monitor.sh` starts `rtl_tcp` (local only) and `rtl_tcp_plus` together and restarts both if either one dies.

The server needs a C compiler, `libm` and pthreads; nothing else.

## Measured so far

Test signals through the 2.048 MS/s to 256 kS/s path (3 stages):

| What | Result |
|---|---|
| Tone inside the pass-band (90 kHz) | 0.000 dB |
| Alias folding in from 170 kHz | -84.5 dB |
| Alias folding in from 600 kHz | -150 dB |
| 20 dB stronger neighbour, after tuning | -65 dB below the wanted signal (85 dB of rejection) |
| Any block size | identical output |
| CPU, whole path, 2.048 MS/s in | about 1 % of one Apple-silicon core; **not measured on an ARM board** |

The whole server, with a client connected, took about 1.5 % of one core and 1.6 MB of memory on that Mac.
These are synthetic tones, not antenna signals.
