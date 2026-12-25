#!/usr/bin/env python3
"""Minimal local HTTPS fixture for the R08F2C dedup regression test.

Routes:
  /warm                      immediate 200 (used to produce a completed CURLmsg)
  /img/slowdedup/*.jpg       200 valid JPEG sent slowly (1.2 s) to keep the
                             fallback network Read in flight while a second
                             concurrent Read starts.
Every request path is appended to stats_path immediately.
"""
import ssl
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit

cert, key, stats_path, port_path, jpeg_path = sys.argv[1:6]
JPEG = Path(jpeg_path).read_bytes()
lock = threading.Lock()


def log_path(path):
    with lock:
        with open(stats_path, "a", encoding="utf-8") as f:
            f.write(path + "\n")
            f.flush()


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, fmt, *args):
        pass

    def do_GET(self):
        path = urlsplit(self.path).path
        log_path(path)
        if path == "/warm":
            body = b"ok"
            self.send_response(200)
            self.send_header("Content-Type", "text/plain")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        if path.startswith("/img/slowdedup/"):
            try:
                self.send_response(200)
                self.send_header("Content-Type", "image/jpeg")
                self.send_header("Content-Length", str(len(JPEG)))
                self.end_headers()
                chunks = 40
                step = max(1, (len(JPEG) + chunks - 1) // chunks)
                for off in range(0, len(JPEG), step):
                    self.wfile.write(JPEG[off:off + step])
                    self.wfile.flush()
                    time.sleep(0.03)
            except (BrokenPipeError, ConnectionResetError, OSError):
                self.close_connection = True
            return
        body = b"not found"
        self.send_response(404)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


class Server(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True


httpd = Server(("127.0.0.1", 0), Handler)
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx.load_cert_chain(cert, key)
httpd.socket = ctx.wrap_socket(httpd.socket, server_side=True)
Path(port_path).write_text(str(httpd.server_address[1]), encoding="utf-8")
try:
    httpd.serve_forever()
except KeyboardInterrupt:
    pass
finally:
    httpd.server_close()
