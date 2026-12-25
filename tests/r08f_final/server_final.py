#!/usr/bin/env python3
"""Local HTTPS fixture for R08F-FINAL host tests.

Routes:
  /warm                  200 text (fast completed request)
  /img/flaky/*.jpg       first request 404, next requests 200 valid JPEG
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
flaky_seen = {}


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
        if path.startswith("/img/flaky/"):
            with lock:
                count = flaky_seen.get(path, 0) + 1
                flaky_seen[path] = count
            if count == 1:
                body = b"not found"
                self.send_response(404)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
                return
            try:
                self.send_response(200)
                self.send_header("Content-Type", "image/jpeg")
                self.send_header("Content-Length", str(len(JPEG)))
                self.end_headers()
                self.wfile.write(JPEG)
                self.wfile.flush()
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
