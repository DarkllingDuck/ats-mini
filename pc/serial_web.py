"""Run the radio's web app on this PC, controlling it over USB (no Wi-Fi needed).

  python serial_web.py --port COM6
"""
import argparse
import json
import pathlib
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import atsmini

PAGE = pathlib.Path(__file__).resolve().parent.parent / "ats-mini" / "PageApp.h"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    atsmini.add_arguments(ap)
    ap.add_argument("--listen", type=int, default=0, help="local port (default: random)")
    args = ap.parse_args()
    radio = atsmini.connect(args)

    class Handler(BaseHTTPRequestHandler):
        def reply(self, code, kind, body):
            self.send_response(code)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.path != "/":
                return self.reply(404, "text/plain", b"Not found")
            html = PAGE.read_text(encoding="utf-8").split('R"HTML(', 1)[1].split(')HTML"', 1)[0]
            self.reply(200, "text/html; charset=utf-8", html.encode())

        def do_POST(self):
            # JSON content type only, so other web pages cannot drive the radio
            if self.path != "/api" or not self.headers.get("Content-Type", "").startswith("application/json"):
                return self.reply(404, "text/plain", b"Not found")
            try:
                request = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                result = radio.call(request)
            except Exception as error:
                result = {"ok": False, "error": str(error)}
            self.reply(200, "application/json", json.dumps(result).encode())

        def log_message(self, *_):
            pass

    server = ThreadingHTTPServer(("127.0.0.1", args.listen), Handler)
    url = f"http://127.0.0.1:{server.server_port}/"
    print(url, flush=True)
    if not args.listen:
        webbrowser.open(url)
    server.serve_forever()


if __name__ == "__main__":
    main()
