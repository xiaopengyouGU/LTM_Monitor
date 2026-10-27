#!/usr/bin/env python3
import argparse
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path


def parse_args():
    parser = argparse.ArgumentParser()
    parser.add_argument("--image", required=True)
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8000)
    parser.add_argument("--fps", type=float, default=10.0)
    return parser.parse_args()


ARGS = parse_args()
IMAGE_PATH = Path(ARGS.image).resolve()
if not IMAGE_PATH.is_file():
    raise SystemExit(f"image not found: {IMAGE_PATH}")
IMAGE = IMAGE_PATH.read_bytes()
BOUNDARY = b"ltm-local-demo-boundary"


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/":
            body = (
                "<!doctype html><meta charset='utf-8'>"
                "<title>LTM Local JPEG</title>"
                "<body style='margin:0;background:#111;color:#eee;"
                "font:16px sans-serif;text-align:center'>"
                "<h2>LTM Monitor local MJPEG test</h2>"
                f"<img src='/stream' style='max-width:95vw;max-height:85vh'>"
                "<p><a style='color:#8ec5ff' href='/image'>single image</a>"
                " &nbsp; <a style='color:#8ec5ff' href='/stream'>/stream</a></p>"
                "</body>"
            ).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return

        if self.path == "/image":
            self.send_response(200)
            self.send_header("Content-Type", "image/jpeg")
            self.send_header("Content-Length", str(len(IMAGE)))
            self.end_headers()
            self.wfile.write(IMAGE)
            return

        if self.path == "/stream":
            self.send_response(200)
            self.send_header(
                "Content-Type",
                f"multipart/x-mixed-replace; boundary={BOUNDARY.decode()}",
            )
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            part_header = (
                b"--"
                + BOUNDARY
                + b"\r\nContent-Type: image/jpeg\r\nContent-Length: "
                + str(len(IMAGE)).encode()
                + b"\r\n\r\n"
            )
            try:
                while True:
                    self.wfile.write(part_header)
                    self.wfile.write(IMAGE)
                    self.wfile.write(b"\r\n")
                    self.wfile.flush()
                    time.sleep(max(0.01, 1.0 / ARGS.fps))
            except (BrokenPipeError, ConnectionResetError):
                pass
            return

        self.send_error(404)

    def log_message(self, fmt, *args):
        print(f"{self.address_string()} {fmt % args}", flush=True)


print(
    f"Serving {IMAGE_PATH.name}: http://{ARGS.host}:{ARGS.port}/ "
    f"and /stream",
    flush=True,
)
ThreadingHTTPServer((ARGS.host, ARGS.port), Handler).serve_forever()
