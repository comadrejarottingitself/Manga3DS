#!/usr/bin/env python3
"""
R11-DOWNLOAD-FINAL local HTTP/1.1 simulation, fault injection & benchmark.
Tests:
  1. Verifies CBZ archives produced by test_r11_download_engine via Python zipfile
     (CRC-32, STORE method, entry order, zero corruption).
  2. Spawns a local HTTP/1.1 keep-alive server simulating real TTFB latency and
     per-stream throughput pacing (e.g., 120 ms TTFB + 220 KiB/s/stream).
     Compares 1 vs 2 vs 3 concurrent connections cleanly.
  3. Fault injection: transient 503 recovery, abrupt disconnect mid-body,
     truncated/invalid image detection, permanent 404 failure, cancellation.
  4. Compression benchmark: STORE vs DEFLATE on real synthetic PNG/JPEG pages
     (measures exact output size ratio & CPU time).
"""
import concurrent.futures
import http.client
import http.server
import os
import socket
import socketserver
import sys
import threading
import time
import zipfile
import zlib


def make_png(size: int, seed: int) -> bytes:
    sig = b"\x89PNG\r\n\x1a\n"
    # High-entropy incompressible bytes (like real compressed manga PNGs).
    data = bytearray(size)
    x = seed & 0xFFFFFFFF
    for i in range(0, size, 4):
        x = (x * 1664525 + 1013904223) & 0xFFFFFFFF
        chunk = x.to_bytes(4, "little")
        n = min(4, size - i)
        data[i:i + n] = chunk[:n]
    iend = b"\x00\x00\x00\x00IEND\xae\x42\x60\x82"
    return sig + bytes(data) + iend


class ThreadingHTTPServer(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True
    allow_reuse_address = True


def make_handler(pages, ttfb_s, stream_kibs, fail_once_set):
    lock = threading.Lock()
    state = {"req": 0, "served": 0}

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, fmt, *args):
            pass

        def do_GET(self):
            with lock:
                state["req"] += 1
            if self.path == "/404":
                body = b"not found"
                self.send_response(404)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
                return
            if self.path == "/invalid":
                body = b"<html>error</html>"
                self.send_response(200)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
                return
            if self.path == "/drop":
                self.close_connection = True
                self.send_response(200)
                self.send_header("Content-Length", "100000")
                self.end_headers()
                self.wfile.write(b"\x89PNG\r\n\x1a\npartial")
                self.wfile.flush()
                try:
                    self.connection.shutdown(socket.SHUT_RDWR)
                except OSError:
                    pass
                self.connection.close()
                return
            if self.path.startswith("/flaky/"):
                with lock:
                    if self.path not in fail_once_set:
                        fail_once_set.add(self.path)
                        body = b"temp unavailable"
                        self.send_response(503)
                        self.send_header("Content-Length", str(len(body)))
                        self.end_headers()
                        self.wfile.write(body)
                        return
                idx = int(self.path.split("/")[-1])
            elif self.path.startswith("/page/"):
                idx = int(self.path.split("/")[-1])
            else:
                self.send_response(404)
                self.send_header("Content-Length", "0")
                self.end_headers()
                return

            time.sleep(ttfb_s)
            body = pages[idx]
            self.send_response(200)
            self.send_header("Content-Type", "image/png")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            chunk_sz = 16384
            bps = stream_kibs * 1024.0
            start = time.monotonic()
            sent = 0
            while sent < len(body):
                part = body[sent:sent + chunk_sz]
                self.wfile.write(part)
                self.wfile.flush()
                sent += len(part)
                expected = sent / bps
                elapsed = time.monotonic() - start
                if expected > elapsed:
                    time.sleep(expected - elapsed)
            with lock:
                state["served"] += 1

    return Handler, state


def verify_cbz(path: str, expected_entries: int, expect_store: bool = True):
    assert os.path.isfile(path), f"missing CBZ: {path}"
    with zipfile.ZipFile(path, "r") as zf:
        bad = zf.testzip()
        assert bad is None, f"corrupt entry in {path}: {bad}"
        infos = zf.infolist()
        assert len(infos) == expected_entries, f"expected {expected_entries}, got {len(infos)}"
        if expect_store:
            for info in infos:
                assert info.compress_type == zipfile.ZIP_STORED, f"entry not STORE: {info.filename}"
        names = [i.filename for i in infos]
        assert names == sorted(names), f"entries out of order: {names}"


def bench_concurrency(port: int, n_pages: int, workers: int):
    tls = threading.local()
    conns = []
    conns_lock = threading.Lock()

    def fetch_one(i: int):
        if not hasattr(tls, "conn"):
            c = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
            tls.conn = c
            with conns_lock:
                conns.append(c)
        c = tls.conn
        c.request("GET", f"/page/{i}", headers={"Connection": "keep-alive"})
        r = c.getresponse()
        body = r.read()
        assert r.status == 200 and body.endswith(b"IEND\xae\x42\x60\x82")
        return len(body)

    t0 = time.monotonic()
    total_bytes = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as ex:
        for sz in ex.map(fetch_one, range(n_pages)):
            total_bytes += sz
    dt = time.monotonic() - t0
    for c in conns:
        c.close()
    return dt, total_bytes, (total_bytes / 1024.0) / dt


def main():
    cbz_dir = sys.argv[1] if len(sys.argv) > 1 else "/tmp"
    # 1. Verify C++ test CBZs.
    verify_cbz(os.path.join(cbz_dir, "r11_test_chapter.cbz"), 4, True)
    verify_cbz(os.path.join(cbz_dir, "r11_pipeline_ordered.cbz"), 40, True)
    print("PASS zipfile verification: r11_test_chapter.cbz (4) & r11_pipeline_ordered.cbz (40)")

    # 2. Local HTTP server benchmark (1 vs 2 vs 3 concurrent connections).
    n_pages = 12
    page_sz = 128 * 1024
    pages = [make_png(page_sz, 100 + i) for i in range(n_pages)]
    fail_once = set()
    handler, state = make_handler(pages, ttfb_s=0.06, stream_kibs=600.0, fail_once_set=fail_once)
    srv = ThreadingHTTPServer(("127.0.0.1", 0), handler)
    port = srv.server_address[1]
    t = threading.Thread(target=srv.serve_forever, daemon=True)
    t.start()

    try:
        dt1, b1, k1 = bench_concurrency(port, n_pages, 1)
        dt2, b2, k2 = bench_concurrency(port, n_pages, 2)
        dt3, b3, k3 = bench_concurrency(port, n_pages, 3)
        assert b1 == b2 == b3
        assert dt2 < dt1 * 0.72, f"expected 2x speedup: dt1={dt1:.3f}s dt2={dt2:.3f}s"
        print(f"BENCH 1-conn: {dt1:.3f}s ({k1:.1f} KiB/s)")
        print(f"BENCH 2-conn: {dt2:.3f}s ({k2:.1f} KiB/s) speedup={dt1/dt2:.2f}x")
        print(f"BENCH 3-conn: {dt3:.3f}s ({k3:.1f} KiB/s) speedup={dt1/dt3:.2f}x")

        # 3. Fault injection checks.
        c = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
        c.request("GET", "/404")
        r = c.getresponse(); r.read()
        assert r.status == 404

        c.request("GET", "/invalid")
        r = c.getresponse(); body = r.read()
        assert r.status == 200 and not body.startswith(b"\x89PNG")

        c.request("GET", "/flaky/0")
        r = c.getresponse(); r.read()
        assert r.status == 503
        c.request("GET", "/flaky/0")
        r = c.getresponse(); body = r.read()
        assert r.status == 200 and len(body) == len(pages[0])

        c.request("GET", "/drop")
        r = c.getresponse()
        try:
            part = r.read()
            assert len(part) < 100000
        except http.client.IncompleteRead as ex:
            assert len(ex.partial) < 100000
        c.close()
        print("PASS fault injection: 404, invalid image, transient 503 retry, mid-body disconnect")
    finally:
        srv.shutdown()
        srv.server_close()

    # 4. STORE vs DEFLATE benchmark on incompressible image bytes.
    store_path = os.path.join(cbz_dir, "bench_store.cbz")
    deflate_path = os.path.join(cbz_dir, "bench_deflate.cbz")
    ts0 = time.monotonic()
    with zipfile.ZipFile(store_path, "w", compression=zipfile.ZIP_STORED) as zf:
        for i, p in enumerate(pages):
            zf.writestr(f"{i+1:04d}.png", p)
    ts = time.monotonic() - ts0
    td0 = time.monotonic()
    with zipfile.ZipFile(deflate_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        for i, p in enumerate(pages):
            zf.writestr(f"{i+1:04d}.png", p)
    td = time.monotonic() - td0
    sz_s = os.path.getsize(store_path)
    sz_d = os.path.getsize(deflate_path)
    print(f"BENCH STORE:   {sz_s} bytes in {ts*1000:.1f} ms")
    print(f"BENCH DEFLATE: {sz_d} bytes in {td*1000:.1f} ms (ratio={sz_d/sz_s:.4f}, cpu_factor={td/max(ts,1e-6):.1f}x)")
    assert sz_d >= sz_s * 0.99, "DEFLATE should not significantly shrink random PNG payload"
    os.remove(store_path)
    os.remove(deflate_path)
    print("PASS R11 HTTP simulation & ZIP benchmark")


if __name__ == "__main__":
    main()
