#!/usr/bin/env python3
"""A stand-in for rtl_tcp: serves 2.048 MS/s of 8-bit IQ made of tones at absolute frequencies,
as the dongle would see them given the centre frequency the client sets. Logs every command.

    fake_rtl_tcp.py PORT LOGFILE FREQ_HZ:AMPLITUDE [FREQ_HZ:AMPLITUDE ...]
"""
import socket, struct, sys, threading, time
import numpy as np

RATE = 2_048_000  # until the client sets another
BLOCK = 8192  # complex samples, as rtl_tcp's 16384 bytes

def main():
    port, logfile = int(sys.argv[1]), sys.argv[2]
    tones = [(float(a.split(":")[0]), float(a.split(":")[1])) for a in sys.argv[3:]]
    log = open(logfile, "w", buffering=1)
    srv = socket.socket(); srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("127.0.0.1", port)); srv.listen(1)
    while True:
        conn, _ = srv.accept()
        state = {"centre": 100_000_000, "rate": RATE, "alive": True}
        conn.sendall(b"RTL0" + struct.pack(">II", 5, 29))
        log.write("connected\n")

        def commands():
            buf = b""
            try:
                while True:
                    d = conn.recv(64)
                    if not d: break
                    buf += d
                    while len(buf) >= 5:
                        cmd, val = buf[0], struct.unpack(">I", buf[1:5])[0]
                        buf = buf[5:]
                        if cmd == 1: state["centre"] = val
                        if cmd == 2: state["rate"] = val
                        log.write(f"cmd {cmd:#04x} {val}\n")
            except OSError:
                pass
            state["alive"] = False
        threading.Thread(target=commands, daemon=True).start()

        n = 0
        t0 = time.perf_counter()
        rng = np.random.default_rng(1)
        try:
            while state["alive"]:
                k = np.arange(n, n + BLOCK)
                z = np.zeros(BLOCK, dtype=np.complex128)
                for f, a in tones:
                    z += a * np.exp(2j * np.pi * (f - state["centre"]) * k / state["rate"])
                z += 0.002 * (rng.standard_normal(BLOCK) + 1j * rng.standard_normal(BLOCK))
                out = np.empty(BLOCK * 2, dtype=np.uint8)
                out[0::2] = np.clip(np.rint(z.real * 127.5 + 127.5), 0, 255)
                out[1::2] = np.clip(np.rint(z.imag * 127.5 + 127.5), 0, 255)
                conn.sendall(out.tobytes())
                n += BLOCK
                lag = t0 + n / state["rate"] - time.perf_counter()
                if lag > 0: time.sleep(lag)
        except OSError:
            pass
        conn.close()
        log.write("disconnected\n")

main()
