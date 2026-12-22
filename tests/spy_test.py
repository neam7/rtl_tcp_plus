#!/usr/bin/env python3
"""End to end check: fake rtl_tcp -> rtl_tcp_plus -> a SpyServer client written here.
Needs python3 and numpy. Run from the repository root:  python3 tests/spy_test.py"""
import os, signal, socket, struct, subprocess, sys, time
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "build", "rtl_tcp_plus")
FAKE_PORT, SPY_PORT = 5601, 5602
RATE = int(sys.argv[1]) if len(sys.argv) > 1 else 1_024_000   # the dongle rate the server is started with
STG = (RATE // 256000).bit_length() - 1                          # decimation stages that give 256 kS/s
LOG = "/tmp/rtl_tcp_plus_fake.log"
VERSION = (2 << 24) | 1700
WANTED, NEIGHBOUR = 7_100_000, 7_270_000
failures = 0

def check(ok, text):
    global failures
    print(("  ok    " if ok else "  FAIL  ") + text)
    failures += 0 if ok else 1

def cmd(sock, kind, body=b""):
    sock.sendall(struct.pack("<II", kind, len(body)) + body)

def setting(sock, what, value):
    cmd(sock, 2, struct.pack("<II", what, value))

def read_msg(sock):
    h = b""
    while len(h) < 20:
        d = sock.recv(20 - len(h))
        if not d: raise EOFError
        h += d
    _, mtype, stream, _, size = struct.unpack("<IIIII", h)
    body = b""
    while len(body) < size:
        d = sock.recv(size - len(body))
        if not d: raise EOFError
        body += d
    return mtype & 0xFFFF, mtype >> 16, body

def collect(sock, seconds):
    """IQ for a while: (samples as complex floats, gain field, message type, seconds)."""
    t0 = time.time(); parts = []; gain = None; mt = None
    while time.time() - t0 < seconds:
        t, g, body = read_msg(sock)
        if t in (100, 101):
            gain, mt = g, t
            if t == 101:
                v = np.frombuffer(body, dtype="<i2").astype(np.float64) / 32768.0
            else:
                v = (np.frombuffer(body, dtype=np.uint8).astype(np.float64) - 128.0) / (128.0 * 10 ** (g / 20))
            parts.append(v[0::2] + 1j * v[1::2])
    return np.concatenate(parts), gain, mt, time.time() - t0

def level(z, f, fs):
    n = np.arange(len(z))
    return abs(np.mean(z * np.exp(-2j * np.pi * f * n / fs)))

def log_lines():
    return open(LOG).read().splitlines()

def main():
    fake = subprocess.Popen([sys.executable, os.path.join(ROOT, "tests", "fake_rtl_tcp.py"), str(FAKE_PORT), LOG,
                             f"{WANTED}:0.1", f"{NEIGHBOUR}:0.5"])
    time.sleep(1.0)
    server = subprocess.Popen([BIN, "-p", str(SPY_PORT), "-P", str(FAKE_PORT), "-f", str(WANTED), "-r", str(RATE)], stderr=subprocess.PIPE)
    time.sleep(0.5)
    try:
        s = socket.create_connection(("127.0.0.1", SPY_PORT), timeout=5)
        cmd(s, 0, struct.pack("<I", VERSION) + b"test")
        t, _, body = read_msg(s)
        info = struct.unpack("<12I", body)
        print("device info:", info)
        check(t == 0 and info[0] == 3 and info[2] == RATE and info[6] == 28, f"device info: RTL-SDR, {RATE} S/s, gain steps 0 to 28")
        t, _, body = read_msg(s)
        check(t == 1, "client sync follows")
        setting(s, 100, 2); setting(s, 102, STG); setting(s, 0, 1); setting(s, 101, WANTED); setting(s, 1, 1)

        collect(s, 0.7)  # warm-up: the dongle was just tuned and its first 160 ms are muted
        z, gain, mt, secs = collect(s, 2.5)
        rate = 256000
        wanted, alias = level(z, 0, rate), level(z, -86000, rate)
        print(f"  int16, 256 kS/s: {len(z)/secs:.0f} S/s, wanted {wanted:.3f}, neighbour's alias {20*np.log10(alias/wanted):.1f} dB")
        check(mt == 101 and gain == 0, "16-bit messages with no digital gain")
        check(abs(20 * np.log10(wanted / 0.1)) < 1.0, "wanted tone at its true level (0.100)")
        check(20 * np.log10(alias / wanted) < -55, "5x stronger neighbour 170 kHz away is folded out of the way")
        check(abs(len(z) / secs - rate) < rate * 0.03, "about 256000 samples per second")
        hw_cmds = [l for l in log_lines() if l.startswith("cmd 0x01 ")]
        check(hw_cmds == [f"cmd 0x01 {WANTED + RATE // 8}"], f"the dongle was tuned once, {RATE // 8} Hz above the signal ({hw_cmds})")

        setting(s, 101, NEIGHBOUR)
        time.sleep(0.3); collect(s, 0.3)
        z, *_ = collect(s, 1.5)
        z = z[int(0.3 * 256000):]
        check(abs(20 * np.log10(level(z, 0, rate) / 0.5)) < 1.0, "tuning to the neighbour inside the window moves the mixer")
        check(len([l for l in log_lines() if l.startswith("cmd 0x01 ")]) == 1, "...without touching the dongle")

        setting(s, 101, 14_000_000)
        time.sleep(0.5)
        hw_cmds = [l for l in log_lines() if l.startswith("cmd 0x01 ")]
        check(len(hw_cmds) == 2 and hw_cmds[-1].endswith(str(14_000_000 + RATE // 8)), f"far away: the dongle retunes an eighth of its rate above ({hw_cmds[-1] if hw_cmds else None})")

        setting(s, 101, WANTED); setting(s, 102, 5)
        want5 = RATE >> 5
        time.sleep(0.8); collect(s, 0.5)
        z, _, _, secs = collect(s, 3.0)
        check(abs(len(z) / secs - want5) < want5 * 0.05, f"stage 5 gives about {want5} S/s ({len(z)/secs:.0f})")

        setting(s, 100, 1); setting(s, 103, 18); setting(s, 102, STG)
        time.sleep(0.5); collect(s, 0.5)
        z, gain, mt, secs = collect(s, 2.0)
        z = z[int(0.3 * 256000):]
        check(mt == 100 and gain == 18, f"8-bit messages carry the digital gain they used ({mt}, {gain} dB)")
        check(abs(20 * np.log10(level(z, 0, rate) / 0.1)) < 1.5, "level is right after dividing the gain out")

        setting(s, 2, 5); time.sleep(0.3)
        lines = log_lines()
        check("cmd 0x0d 5" in lines and "cmd 0x03 1" in lines, "a gain step reaches the dongle as manual mode and index 5")

        cmd(s, 3)
        got = False
        for _ in range(200):
            t, _, _ = read_msg(s)
            if t == 2: got = True; break
        check(got, "ping is answered")
        s.close()
        time.sleep(0.5)
        check(any(l == "disconnected" for l in log_lines()), "the dongle is released when the client leaves")

        s2 = socket.create_connection(("127.0.0.1", SPY_PORT), timeout=5)
        cmd(s2, 0, struct.pack("<I", VERSION) + b"again")
        t, _, _ = read_msg(s2)
        check(t == 0, "a second client can connect afterwards")
        s2.close()
    finally:
        server.send_signal(signal.SIGTERM); fake.kill()
        server.wait(timeout=5)
        print(server.stderr.read().decode()[-600:])
    print("all passed" if not failures else f"{failures} FAILED")
    return 1 if failures else 0

sys.exit(main())
