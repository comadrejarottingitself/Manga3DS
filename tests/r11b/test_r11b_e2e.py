#!/usr/bin/env python3
"""R11B-DOWNLOAD-FINAL host end-to-end tests.

Starts a local HTTP/1.1 keep-alive server and drives the real production
download engine (ChapterCommitSession + image validation + retries + publish)
through tests/r11b/test_r11b_e2e. Verifies every produced CBZ with zipfile:
all entries present, in order, STORE method, CRC valid and byte-identical to
the served pages. Also verifies failure, retry, truncation, reconnection,
large images and cancellation paths, and compares 1 vs 2 persistent
connections (host-only numbers, NOT console measurements).
"""
import hashlib
import http.server
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import zipfile

PNG_SIG = b"\x89PNG\r\n\x1a\n"
PNG_IEND = b"\x00\x00\x00\x00IEND\xaeB`\x82"
MASK7F = bytes(b & 0x7F for b in range(256))


def gen_page(base, index, count):
    # Last page is JPEG, others PNG; deterministic payload byte-identical
    # with what the server sends.
    is_jpg = (index == count - 1) and base not in ("/big",)
    if base == "/big":
        size = 1500000 if index < 2 else 1200000
    else:
        size = 20000 + index * 1373 + (len(base) * 29)
    chunks = []
    need = size
    ctr = 0
    while need > 0:
        d = hashlib.sha256(f"{base}:{index}:{ctr}".encode()).digest()
        chunks.append(d)
        need -= len(d)
        ctr += 1
    payload = b"".join(chunks)[:size]
    if is_jpg:
        payload = payload.translate(MASK7F)
        return b"\xff\xd8\xff\xe0" + payload + b"\xff\xd9"
    return PNG_SIG + payload + PNG_IEND


def page_name(index, count, base):
    is_jpg = (index == count - 1) and base not in ("/big",)
    return f"{index + 1:04d}.{'jpg' if is_jpg else 'png'}"


CH = {
    "/slow": 12,
    "/inline": 10,
    "/retry503": 6,
    "/drop": 6,
    "/notfound": 6,
    "/trunc": 6,
    "/big": 3,
    "/cancel": 12,
    "/fast24": 24,
}
SLOW_DELAY = {"/slow": (0, 0.35), "/inline": (0, 0.25), "/cancel": (0, 0.30)}
FAIL_INDEX = {"/retry503": 2, "/drop": 2, "/notfound": 2, "/trunc": 2}


class State:
    def __init__(self):
        self.lock = threading.Lock()
        self.attempts = {}
        self.hits = {}

    def bump(self, key):
        with self.lock:
            self.hits[key] = self.hits.get(key, 0) + 1
            return self.hits[key]


def make_handler(state):
    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, *args):
            pass

        def _send(self, code, body, content_type="application/octet-stream", close=False):
            self.send_response(code)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Connection", "close" if close else "keep-alive")
            self.end_headers()
            if body:
                self.wfile.write(body)

        def do_GET(self):
            parsed = urllib.parse.urlparse(self.path)
            path = parsed.path
            parts = [p for p in path.split("/") if p]
            if not parts:
                self._send(404, b"no")
                return
            base = "/" + parts[0]
            if base not in CH:
                self._send(404, b"unknown")
                return
            count = CH[base]
            state.bump((base, "all"))
            if len(parts) == 2 and parts[1] == "chapter":
                if base == "/slow" or base == "/inline" or base == "/cancel":
                    time.sleep(0.02)
                lines = "\n".join(f"{base}/p/{i}" for i in range(count)) + "\n"
                self._send(200, lines.encode(), "text/plain; charset=utf-8")
                return
            if len(parts) == 3 and parts[1] == "p":
                try:
                    idx = int(parts[2])
                except ValueError:
                    self._send(404, b"bad")
                    return
                if idx < 0 or idx >= count:
                    self._send(404, b"range")
                    return
                slow = SLOW_DELAY.get(base)
                if slow and slow[0] == idx:
                    time.sleep(slow[1])
                if base == "/notfound" and idx == FAIL_INDEX[base]:
                    self._send(404, b"<html>404</html>", "text/html")
                    return
                if base == "/retry503" and idx == FAIL_INDEX[base]:
                    n = state.bump((base, idx))
                    if n == 1:
                        self._send(503, b"busy", "text/plain")
                        return
                body = gen_page(base, idx, count)
                if base == "/trunc" and idx == FAIL_INDEX[base]:
                    body = body[: len(body) - 24]  # complete HTTP, invalid image
                if base == "/drop" and idx == FAIL_INDEX[base]:
                    n = state.bump((base, idx))
                    if n == 1:
                        # Announce a full body, send half, drop the connection.
                        self.send_response(200)
                        self.send_header("Content-Type", "image/png")
                        self.send_header("Content-Length", str(len(body)))
                        self.end_headers()
                        self.wfile.write(body[: len(body) // 2])
                        self.wfile.flush()
                        self.close_connection = True
                        return
                self._send(200, body, "image/png")
                return
            self._send(404, b"bad")

    return Handler


def verify_cbz(cbz_path, base, expect_count=None):
    count = CH[base] if expect_count is None else expect_count
    assert os.path.isfile(cbz_path), f"missing {cbz_path}"
    with zipfile.ZipFile(cbz_path, "r") as z:
        assert z.testzip() is None, "CRC failure in CBZ"
        infos = z.infolist()
        assert len(infos) == count, f"entries {len(infos)} != {count}"
        for i, info in enumerate(infos):
            want_name = page_name(i, count, base)
            assert info.filename == want_name, f"entry {i}: {info.filename} != {want_name}"
            assert info.compress_type == zipfile.ZIP_STORED, f"entry {i} not STORE"
            got = z.read(info)
            want = gen_page(base, i, count)
            assert len(got) == len(want), f"entry {i} size {len(got)} != {len(want)}"
            assert got == want, f"entry {i} payload differs"
        assert z.comment == b""
    # Check raw local headers in order too (no hidden reordering in central dir).
    with open(cbz_path, "rb") as f:
        data = f.read()
    pos = 0
    for i in range(count):
        assert data[pos:pos + 4] == b"PK\x03\x04", f"bad local header at entry {i}"
        name_len = int.from_bytes(data[pos + 26:pos + 28], "little")
        extra_len = int.from_bytes(data[pos + 28:pos + 30], "little")
        size = int.from_bytes(data[pos + 18:pos + 22], "little")
        name = data[pos + 30:pos + 30 + name_len].decode()
        assert name == page_name(i, count, base), f"local name {i}: {name}"
        assert data[pos + 8:pos + 10] == b"\x00\x00", "method not STORE"
        pos += 30 + name_len + extra_len + size
    assert data[pos:pos + 4] == b"PK\x01\x02", "central dir missing after entries"
    return count


def run_e2e(binary, port, base, out_path, conns, cancel_after=-1):
    return subprocess.run(
        [binary, str(port), base, out_path, str(conns), str(cancel_after)],
        capture_output=True,
        text=True,
        timeout=90,
    )


def main():
    if len(sys.argv) < 2:
        print("usage: test_r11b_e2e.py <r11b_e2e_binary> [workdir]")
        return 2
    binary = os.path.abspath(sys.argv[1])
    workdir = sys.argv[2] if len(sys.argv) > 2 else tempfile.mkdtemp(prefix="r11b_e2e_")
    os.makedirs(workdir, exist_ok=True)
    state = State()
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), make_handler(state))
    server.daemon_threads = True
    port = server.server_address[1]
    srv_thread = threading.Thread(target=server.serve_forever, daemon=True)
    srv_thread.start()
    passed = 0

    def ok(msg):
        nonlocal passed
        passed += 1
        print(f"PASS: {msg}")

    try:
        # 1. Two persistent connections, out-of-order delivery (page 0 slow).
        out1 = os.path.join(workdir, "slow_2conn.cbz")
        r = run_e2e(binary, port, "/slow", out1, 2)
        assert r.returncode == 0, f"slow/2 failed rc={r.returncode} err={r.stderr} out={r.stdout}"
        assert "mode=threaded" in r.stdout and "conns=2" in r.stdout, r.stdout
        n = verify_cbz(out1, "/slow")
        assert not os.path.exists(out1 + ".part")
        ok(f"e2e /slow 2 connections out-of-order: {n} entries verified ({r.stdout.strip()})")

        # 2. One connection, inline writer (Old 3DS path).
        out2 = os.path.join(workdir, "inline_1conn.cbz")
        r = run_e2e(binary, port, "/inline", out2, 1)
        assert r.returncode == 0, f"inline/1 failed rc={r.returncode} err={r.stderr}"
        assert "mode=inline" in r.stdout and "conns=1" in r.stdout, r.stdout
        assert "seeks=0" in r.stdout, r.stdout
        n = verify_cbz(out2, "/inline")
        ok(f"e2e /inline 1 connection inline writer: {n} entries verified")

        # 3. Transient 503 retried on same persistent connection.
        out3 = os.path.join(workdir, "retry503.cbz")
        r = run_e2e(binary, port, "/retry503", out3, 2)
        assert r.returncode == 0, f"retry503 failed rc={r.returncode} err={r.stderr}"
        assert state.hits.get(("/retry503", 2), 0) >= 2, "503 page was not retried"
        assert "retries=1" in r.stdout or "retries=2" in r.stdout, r.stdout
        n = verify_cbz(out3, "/retry503")
        ok(f"e2e transient HTTP 503 retried and verified: {n} entries")

        # 4. Connection dropped mid-body: reconnect, retry, verified.
        out4 = os.path.join(workdir, "drop.cbz")
        r = run_e2e(binary, port, "/drop", out4, 2)
        assert r.returncode == 0, f"drop failed rc={r.returncode} err={r.stderr}"
        assert state.hits.get(("/drop", 2), 0) >= 2, "dropped page was not retried"
        n = verify_cbz(out4, "/drop")
        ok(f"e2e mid-body connection drop recovered on retry: {n} entries")

        # 5. Large pages (> write buffer) through the threaded writer.
        out5 = os.path.join(workdir, "big.cbz")
        r = run_e2e(binary, port, "/big", out5, 2)
        assert r.returncode == 0, f"big failed rc={r.returncode} err={r.stderr}"
        assert "max_write_call=" in r.stdout, r.stdout
        n = verify_cbz(out5, "/big")
        ok(f"e2e large pages (1.5MB x2 + 1.2MB): {n} entries verified")

        # 6. Permanent 404: chapter fails, no output and no leftover .part.
        out6 = os.path.join(workdir, "notfound.cbz")
        r = run_e2e(binary, port, "/notfound", out6, 2)
        assert r.returncode == 3, f"404 expected rc=3 got {r.returncode} {r.stdout} {r.stderr}"
        assert "status=404" in r.stderr, r.stderr
        assert not os.path.exists(out6) and not os.path.exists(out6 + ".part")
        ok("e2e permanent HTTP 404 fails chapter and leaves no output/.part")

        # 7. Truncated image: validation rejects, only that page's route failed.
        out7 = os.path.join(workdir, "trunc.cbz")
        r = run_e2e(binary, port, "/trunc", out7, 2)
        assert r.returncode == 3, f"trunc expected rc=3 got {r.returncode} {r.stdout} {r.stderr}"
        assert "invalid_image" in r.stderr, r.stderr
        assert not os.path.exists(out7) and not os.path.exists(out7 + ".part")
        ok("e2e truncated image rejected and chapter not published")

        # 8. Cancellation mid-download.
        out8 = os.path.join(workdir, "cancel.cbz")
        r = run_e2e(binary, port, "/cancel", out8, 2, cancel_after=3)
        assert r.returncode == 4, f"cancel expected rc=4 got {r.returncode} {r.stdout} {r.stderr}"
        assert not os.path.exists(out8) and not os.path.exists(out8 + ".part")
        ok("e2e cancellation aborts and leaves no output/.part")

        # 9. Overwrite existing destination on success.
        out9 = os.path.join(workdir, "slow_2conn.cbz")
        with open(out9, "wb") as f:
            f.write(b"broken-old-file")
        r = run_e2e(binary, port, "/slow", out9, 2)
        assert r.returncode == 0, f"overwrite failed rc={r.returncode} err={r.stderr}"
        verify_cbz(out9, "/slow")
        ok("e2e replaces an existing corrupt destination with a verified CBZ")

        # 10. Host-only 1 vs 2 connection measurements (NOT console numbers).
        times = {}
        for conns in (1, 2):
            out = os.path.join(workdir, f"fast24_{conns}.cbz")
            t0 = time.time()
            r = run_e2e(binary, port, "/fast24", out, conns)
            dt = time.time() - t0
            assert r.returncode == 0, f"fast24/{conns} failed: {r.stderr}"
            verify_cbz(out, "/fast24")
            times[conns] = dt
        print(
            "HOST BENCH (localhost loopback, not 3DS hardware): "
            f"24 pages 1 conn={times[1] * 1000:.0f}ms 2 conn={times[2] * 1000:.0f}ms"
        )
        ok("e2e benchmark 24 pages with 1 and 2 persistent connections verified")
    finally:
        server.shutdown()
        server.server_close()
    print(f"R11B E2E: {passed} PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
