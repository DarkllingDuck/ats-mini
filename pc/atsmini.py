"""Send JSON commands to the ATS-Mini over Wi-Fi or USB serial.

  python atsmini.py --host ats-mini.local "{\"cmd\":\"set\",\"freq\":104500000}"
  python atsmini.py --port COM6 "{\"cmd\":\"get\"}"
  python atsmini.py --port COM6 @memories.json     (request read from a file)
"""
import argparse
import base64
import json
import sys
import threading
import time
import urllib.request


class Radio:
    def __init__(self, host=None, port=None, user=None, password=None):
        self.host, self.lock, self.serial = host, threading.Lock(), None
        self.auth = base64.b64encode(f"{user}:{password}".encode()).decode() if user else None
        if port:
            import serial  # pip install pyserial
            self.serial = serial.Serial(baudrate=115200, timeout=1)
            self.serial.dtr = self.serial.rts = False  # Do not reset the radio
            self.serial.port = port
            self.serial.open()

    def call(self, request, timeout=30):
        data = json.dumps(request).encode()
        with self.lock:
            if self.serial:
                self.serial.reset_input_buffer()
                self.serial.write(data + b"\n")
                end = time.time() + timeout
                line = b""
                while time.time() < end:
                    line += self.serial.readline()
                    if line.endswith(b"\n"):
                        if line.startswith(b"{"):
                            return json.loads(line)
                        line = b""  # Skip log output
                raise TimeoutError("no reply from radio")
            headers = {"Content-Type": "application/json"}
            if self.auth:
                headers["Authorization"] = "Basic " + self.auth
            req = urllib.request.Request(f"http://{self.host}/api", data, headers)
            with urllib.request.urlopen(req, timeout=timeout) as response:
                return json.load(response)


def add_arguments(parser):
    parser.add_argument("--host", default="ats-mini.local", help="radio address")
    parser.add_argument("--port", help="use USB serial instead, e.g. COM6")
    parser.add_argument("--user")
    parser.add_argument("--password")


def connect(args):
    return Radio(args.host, args.port, args.user, args.password)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    add_arguments(ap)
    ap.add_argument("request", help="JSON text or @file.json")
    args = ap.parse_args()
    text = args.request
    if text.startswith("@"):
        with open(text[1:], encoding="utf-8") as f:
            text = f.read()
    reply = connect(args).call(json.loads(text))
    print(json.dumps(reply, indent=1))
    sys.exit(0 if reply.get("ok") else 1)
