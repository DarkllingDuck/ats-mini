"""Make SDR++ / SDR# show the ATS-Mini as an RTL-TCP source on 127.0.0.1:1234.

The SI4732 has no IQ output, so the samples are SYNTHETIC: noise shaped by the
radio's signal-strength sweep. You get a waterfall and click-to-tune, but
demodulating in the SDR program only gives noise. Listen on the radio itself.

  pip install numpy
  python rtltcp_bridge.py --host ats-mini.local     (or --port COM6)
"""
import argparse
import socket
import struct
import threading
import time

import numpy as np

import atsmini

BLOCK = 8192


class Source:
    def __init__(self, radio):
        self.radio = radio
        self.freq, self.rate = 100_000_000, 1_024_000
        self.sweep = None  # (from, step, rssi)
        self.tune = None

    def poll(self):
        while True:
            try:
                if self.tune:
                    freq, self.tune = self.tune, None
                    self.radio.call({"cmd": "set", "freq": freq})
                state = self.radio.call({"cmd": "get"})["state"]
                unit = 10_000 if state["mode"] == "FM" else 1_000
                step = max(unit, int(self.rate / 199) // unit * unit)
                points = min(200, int(self.rate / step) + 1)
                r = self.radio.call({"cmd": "sweep", "from": max(0, int(self.freq - self.rate / 2)),
                                     "step": step, "points": points})
                if r.get("ok"):
                    self.sweep = (r["from"], r["step"], r["rssi"])
            except Exception as error:
                print("radio:", error)
                time.sleep(2)
            time.sleep(0.5)

    def block(self):
        bins = self.freq + np.fft.fftfreq(BLOCK, 1 / self.rate)
        level = np.zeros(BLOCK)  # dBuV
        if self.sweep:
            start, step, rssi = self.sweep
            level = np.interp(bins, start + step * np.arange(len(rssi)), rssi, left=0, right=0)
        amplitude = 10 ** (level / 20)
        phase = np.exp(2j * np.pi * np.random.random(BLOCK))
        iq = np.fft.ifft(amplitude * phase) * BLOCK / 40  # Scale: ~60 dBuV near full range
        out = np.empty(BLOCK * 2)
        out[0::2], out[1::2] = iq.real, iq.imag
        return np.clip(out + 127.5, 0, 255).astype(np.uint8).tobytes()


def commands(conn, source):
    buffer = b""
    while data := conn.recv(1024):
        buffer += data
        while len(buffer) >= 5:
            command, value = struct.unpack(">BI", buffer[:5])
            buffer = buffer[5:]
            if command == 0x01 and value != source.freq:
                source.freq = source.tune = value
            elif command == 0x02 and value:
                source.rate = value


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    atsmini.add_arguments(ap)
    args = ap.parse_args()
    source = Source(atsmini.connect(args))
    source.freq = source.radio.call({"cmd": "get"})["state"]["freq"]
    threading.Thread(target=source.poll, daemon=True).start()

    server = socket.create_server(("127.0.0.1", 1234))
    print("RTL-TCP on 127.0.0.1:1234")
    while True:
        conn, _ = server.accept()
        with conn:
            conn.sendall(b"RTL0" + struct.pack(">II", 5, 29))  # Pretend to be an R820T
            threading.Thread(target=commands, args=(conn, source), daemon=True).start()
            sent, start = 0, time.time()
            try:
                while True:
                    conn.sendall(source.block())
                    sent += BLOCK
                    time.sleep(max(0, start + sent / source.rate - time.time()))
            except OSError:
                pass


if __name__ == "__main__":
    main()
