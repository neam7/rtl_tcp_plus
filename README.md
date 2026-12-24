<p align="center">
<b>English</b> ·
<a href="docs/README_ES.md">Español</a> ·
<a href="docs/README_IT.md">Italiano</a> ·
<a href="docs/README_FR.md">Français</a> ·
<a href="docs/README_PT.md">Português</a> ·
<a href="docs/README_JA.md">日本語</a> ·
<a href="docs/README_ZH.md">中文</a>
</p>

# rtl_tcp_plus

A streaming server for the RTL-SDR (including the RTL-SDR Blog V4 on HF) that sends a **narrow,
already filtered slice** of the band instead of all the raw IQ, the way SpyServer does. The goal is a
remote receiver that stays smooth over Wi-Fi and reaches every band the dongle can, for
[DX Pocket](../DXPocket) and any other SpyServer client.

License: BSD 3-Clause (see `LICENSE`). Written from scratch; no code from other projects is used.

## Contents

**[Part 1 · Install on Linux](#p1)**
1. [What you need](#p1-1)
2. [Install the RTL-SDR Blog driver and `rtl_tcp`](#p1-2)
3. [Build and install `rtl_tcp_plus`](#p1-3)
4. [Run it](#p1-4)
5. [Keep it running](#p1-5)
6. [Connect DX Pocket](#p1-6)
7. [Network and safety](#p1-7)
8. [Troubleshooting](#p1-8)

**[Part 2 · Technical](#p2)**
1. [Why](#p2-1)
2. [Design](#p2-2)
3. [Signal path](#p2-3)
4. [Window and retuning](#p2-4)
5. [Protocols](#p2-5)
6. [Options](#p2-6)
7. [Status](#p2-7)
8. [Measurements](#p2-8)
9. [Build and test](#p2-9)

---

<a id="p1"></a>
# Part 1 · Install on Linux

The steps below are for Debian, Ubuntu and Raspberry Pi OS (`apt`); the package names for Fedora and
Arch are given too. The server was tested with a real RTL-SDR Blog V4 from another machine on the LAN
(see [Status](#p2-7)). The Linux commands in this part follow the instructions of the drivers and of
this project's `Makefile`; they were not all run again for this guide, so tell us if one fails.

<a id="p1-1"></a>
## 1.1 What you need

- A Linux computer or board (an ARM64 one such as a Raspberry Pi works in principle; its CPU use has
  **not been measured**), on the same network as your phone.
- An RTL-SDR dongle. For HF (below 28.8 MHz) on the **RTL-SDR Blog V4** you need the Blog build of the driver.
- A C compiler, `make`, `git`, `cmake` and the `libusb` headers.

```
# Debian, Ubuntu, Raspberry Pi OS
sudo apt update
sudo apt install build-essential git cmake pkg-config libusb-1.0-0-dev

# Fedora
sudo dnf install gcc make git cmake pkgconf-pkg-config libusb1-devel

# Arch
sudo pacman -S base-devel git cmake libusb
```

<a id="p1-2"></a>
## 1.2 Install the RTL-SDR Blog driver and `rtl_tcp`

`rtl_tcp_plus` does not talk to the USB dongle itself: it reads a local `rtl_tcp`, which carries the
GPL `librtlsdr`. Use the **RTL-SDR Blog** fork, so the V4 up-converter (HF) works.

If you installed `rtl-sdr` from your distribution, remove it first, so it does not hide the Blog build:

```
sudo apt purge ^librtlsdr
sudo apt remove rtl-sdr
```

Then build and install the Blog driver:

```
git clone https://github.com/rtlsdrblog/rtl-sdr-blog
cd rtl-sdr-blog
mkdir build && cd build
cmake ../ -DINSTALL_UDEV_RULES=ON
make
sudo make install
sudo cp ../rtl-sdr.rules /etc/udev/rules.d/
sudo ldconfig
```

Stop the kernel from taking the dongle for TV, then unplug it and plug it back in (or reboot):

```
echo 'blacklist dvb_usb_rtl28xxu' | sudo tee /etc/modprobe.d/blacklist-dvb_usb_rtl28xxu.conf
```

Check that the dongle works:

```
rtl_test -t
```

<a id="p1-3"></a>
## 1.3 Build and install `rtl_tcp_plus`

```
git clone https://github.com/neam7/rtl_tcp_plus.git
cd rtl_tcp_plus
make                  # build/rtl_tcp_plus
make test             # unit tests of the filter and the tuner
sudo make install     # /usr/local/bin/rtl_tcp_plus   (PREFIX=... to change it)
```

It needs only a C compiler, `libm` and pthreads.

<a id="p1-4"></a>
## 1.4 Run it

Two programs, in two terminals (or let [the supervisor](#p1-5) do it):

```
rtl_tcp -a 127.0.0.1 -p 1234      # the dongle; reachable only from this machine
rtl_tcp_plus -p 5555              # SpyServer clients connect here
```

`rtl_tcp_plus -h` lists the options ([Options](#p2-6)). The dongle is opened only while a client is
streaming. It serves **one client at a time**; a second one waits until the first leaves.

<a id="p1-5"></a>
## 1.5 Keep it running

`contrib/rtl-tcp-monitor.sh` starts `rtl_tcp` (local only) and `rtl_tcp_plus` together and starts both
again after 10 s if either one dies. Copy it, edit the paths at its top (`RTL_TCP`, `RTL_TCP_PLUS`, and
**`LOG`**, which points to a home folder of the author) and make it executable:

```
sudo install -m 755 contrib/rtl-tcp-monitor.sh /usr/local/bin/rtl-tcp-monitor.sh
```

To start it at boot, a `systemd` unit (an example, not tested here), saved as `/etc/systemd/system/rtl-tcp-plus.service`:

```
[Unit]
Description=rtl_tcp and rtl_tcp_plus for DX Pocket
After=network-online.target
Wants=network-online.target

[Service]
ExecStart=/usr/local/bin/rtl-tcp-monitor.sh
Restart=always

[Install]
WantedBy=multi-user.target
```

```
sudo systemctl daemon-reload
sudo systemctl enable --now rtl-tcp-plus
```

The script needs `bash` 4.3 or newer (`wait -n`).

<a id="p1-6"></a>
## 1.6 Connect DX Pocket

In DX Pocket open **Remote SDR**, choose the **Airspy** key (SpyServer) and type the address of the
computer, for example `spy://192.168.1.50:5555` or `192.168.1.50:5555`. Do not use the RTL-SDR key
(`rtl://`): that one is for a plain `rtl_tcp` without this server.

<a id="p1-7"></a>
## 1.7 Network and safety

- `rtl_tcp_plus` listens on **all** the interfaces of the computer and has **no password and no encryption**.
  Use it on your home network, or over a VPN such as WireGuard. **Do not forward port 5555 in your router.**
- `rtl_tcp` must stay on `127.0.0.1`, so the raw stream is not exposed.
- If you use a firewall, open the port only to your network, for example with `ufw`:

```
sudo ufw allow from 192.168.1.0/24 to any port 5555 proto tcp
```

<a id="p1-8"></a>
## 1.8 Troubleshooting

| Symptom | What to check |
|---|---|
| `rtl_test` says `usb_claim_interface error -6` or finds no device | The kernel driver has the dongle: do the `blacklist` of step 1.2, unplug and plug the dongle, or reboot. |
| It works only as root | The udev rules are missing: copy `rtl-sdr.rules` to `/etc/udev/rules.d/` and plug the dongle again. |
| No HF on a V4 | You are running `rtl_tcp` from your distribution, not the Blog build. Check with `which rtl_tcp` and reinstall as in 1.2. |
| DX Pocket cannot connect | Is it running? `ss -ltnp \| grep -E '1234\|5555'` must show both ports. Same network? Firewall? |
| The sound stutters or the waterfall crawls | Keep the default `-r 1024000`. Over a weak Wi-Fi, bring the computer closer or use a cable. |
| A second phone cannot connect | One client at a time: wait until the first one leaves. |

---

<a id="p2"></a>
# Part 2 · Technical

<a id="p2-1"></a>
## 2.1 Why

`rtl_tcp` sends every sample the dongle makes: 3.8 Mbit/s at 240 kHz and 15 Mbit/s for wide FM. Over
a Wi-Fi link that stalls for a second the stream arrives late and the waterfall crawls. A server
that filters and decimates next to the dongle sends 5 to 20 times less, and can retune inside the
captured band (about 800 kHz at the default rate) without touching the hardware.

<a id="p2-2"></a>
## 2.2 Design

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

| File | What it does |
|---|---|
| `src/main.c` | Options and start. |
| `src/rtlsrc.c` | The dongle through `rtl_tcp`: connect, read the 12-byte hello, send commands, read IQ. |
| `src/nco.c` | Software tuner: moves a signal inside the captured band down to 0 Hz; the phase carries on, so retuning does not click. |
| `src/decimator.c` | Cascade of 1 to 8 half-band stages of divide by 2; the filter keeps its state, so any block size gives the same stream. |
| `src/spyserver.c` | The SpyServer protocol, the stream thread and the queue to the client. |

<a id="p2-3"></a>
## 2.3 Signal path

1. Read blocks of 16384 bytes (8192 complex samples) of unsigned 8-bit IQ from `rtl_tcp`.
2. Convert to float, about [-1, 1).
3. Mix with the NCO: the wanted signal goes to 0 Hz.
4. Decimate by 2 as many times as the client asked (up to 7 stages).
5. Send as 8-bit or 16-bit IQ, with the digital gain the client set.

The IQ rate sent is the dongle rate shifted right by the stages: 1.024 MS/s gives 512, 256, 128 kS/s and so on.

<a id="p2-4"></a>
## 2.4 Window and retuning

The dongle runs at one fixed rate (1.024 MS/s unless told otherwise) and stays where it is while the
client moves around inside it; the move is the software mixer. The usable window is 39 % of the dongle
rate on each side of the centre, and the dongle is tuned 1/8 of that rate away from the wanted signal, so its
DC spike stays out of the way. The dongle is retuned only when the wanted signal gets near the edge of the window.

`-r` sets the dongle rate. With it at 2.048 MS/s the tuner lets about 2 MHz through, so strong stations around
the one you listen to overload it. Measured on a weak local FM station next to a strong one
(RTL-SDR Blog V4, three runs each):

| Dongle rate | Envelope dips | Std. deviation of the FM signal |
|---|---|---|
| 2.048 MS/s | 6.9 to 7.1 % | 82 kHz (mostly noise) |
| 1.024 MS/s | 2.3 to 2.4 % | 39 kHz |

The cost of the lower rate is a window of about 800 kHz instead of 1.6 MHz before the dongle is retuned,
which is fine for HF and ham bands.

<a id="p2-5"></a>
## 2.5 Protocols

**Towards the dongle (`rtl_tcp`):** a command is one byte and a big endian 32-bit value.

| Byte | Command |
|---|---|
| `0x01` | Frequency |
| `0x02` | Sample rate |
| `0x03` | Gain mode (1 = manual) |
| `0x05` | Frequency correction (ppm) |
| `0x08` | AGC mode |
| `0x0d` | Tuner gain by index |
| `0x0e` | Bias tee (defined, not used) |

**Towards the clients (SpyServer):** version 2.0.1700 (the code writes `(2 << 24) | 1700`), little endian. The client says HELLO; the server answers
DEVICE_INFO (device type 3, RTL-SDR) and CLIENT_SYNC; the client sends settings (IQ format, frequency, decimation,
gain, digital gain, streaming on); IQ messages (type 100 for 8 bit, 101 for 16 bit) flow back. PING is answered.
There is one client at a time; the stream has a queue, and a client that cannot keep up gets the newest data
instead of an ever longer delay (the dropped blocks are counted and logged when it leaves).

<a id="p2-6"></a>
## 2.6 Options

| Option | Meaning | Default |
|---|---|---|
| `-p port` | Where SpyServer clients connect | 5555 |
| `-H host` | Host of the `rtl_tcp` that has the dongle | 127.0.0.1 |
| `-P port` | Its port | 1234 |
| `-g step` | Fixed tuner gain step; automatic when left out | automatic |
| `-r rate` | Dongle sample rate, 225001 to 2400000 | 1024000 |
| `-G steps` | How many gain steps the tuner has | 29 (R820T, R828D) |
| `-c ppm` | Frequency correction, sent at start | 0 |
| `-f hz` | Frequency to start on | 98000000 |
| `-m hz`, `-M hz` | Lowest and highest tunable frequency | 500000 and 1766000000 |

<a id="p2-7"></a>
## 2.7 Status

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

<a id="p2-8"></a>
## 2.8 Measurements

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

<a id="p2-9"></a>
## 2.9 Build and test

```
make                 # build/rtl_tcp_plus
sudo make install    # /usr/local/bin/rtl_tcp_plus (PREFIX=... to change it)
make test            # unit tests of the filter and the tuner
make bench           # CPU cost of the signal path
python3 tests/spy_test.py [dongle rate]   # whole chain against a fake rtl_tcp (needs python3 and numpy)
```

`tests/fake_rtl_tcp.py` is the fake dongle used by that test. License: BSD 3-Clause.
