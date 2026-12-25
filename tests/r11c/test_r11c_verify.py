#!/usr/bin/env python3
"""Verify CBZ archives produced by the R11C host regression suite.

For each expected r11c_*.cbz:
  - Python zipfile opens it and z.testzip() reports no CRC error
  - exact entry count and sequential names 0001.png..NNNN.png
  - every entry is STORE (method 0), non-empty and a valid image boundary
  - local headers are sequential and the EOCD is the last record
Also verifies that no .part or .r11c-bak leftovers remain.
"""
import os
import sys
import zipfile

REQUIRED = {
    "r11c_ok.cbz": 4,
    "r11c_inline.cbz": 3,
}


def check_one(path, want_entries):
    with zipfile.ZipFile(path, "r") as z:
        assert z.testzip() is None, f"CRC failure in {path}"
        infos = z.infolist()
        assert len(infos) == want_entries, f"{path}: {len(infos)} != {want_entries}"
        for i, info in enumerate(infos):
            want_name = f"{i + 1:04d}.png"
            assert info.filename == want_name, f"{path} entry {i}: {info.filename} != {want_name}"
            assert info.compress_type == zipfile.ZIP_STORED, f"{path} entry {i} not STORE"
            assert info.file_size > 0 and info.compress_size == info.file_size
            data = z.read(info)
            assert data[:4] == b"\x89PNG", f"{path} entry {i} not a PNG payload"
            assert len(data) == info.file_size
        assert z.comment == b""
    with open(path, "rb") as f:
        raw = f.read()
    pos = 0
    for i in range(want_entries):
        assert raw[pos:pos + 4] == b"PK\x03\x04", f"{path}: local header {i} missing"
        method = int.from_bytes(raw[pos + 8:pos + 10], "little")
        size = int.from_bytes(raw[pos + 18:pos + 22], "little")
        nlen = int.from_bytes(raw[pos + 26:pos + 28], "little")
        elen = int.from_bytes(raw[pos + 28:pos + 30], "little")
        name = raw[pos + 30:pos + 30 + nlen].decode()
        assert method == 0 and name == f"{i + 1:04d}.png"
        pos += 30 + nlen + elen + size
    assert raw[pos:pos + 4] == b"PK\x01\x02", f"{path}: central directory missing"
    assert raw[-22:-18] == b"PK\x05\x06", f"{path}: EOCD missing"
    eocd = raw[-22:]
    assert int.from_bytes(eocd[8:10], "little") == want_entries
    assert int.from_bytes(eocd[12:16], "little") + int.from_bytes(eocd[16:20], "little") + 22 == len(raw)
    return want_entries


def main():
    d = sys.argv[1] if len(sys.argv) > 1 else "/tmp"
    checked = 0
    for name, count in REQUIRED.items():
        path = os.path.join(d, name)
        assert os.path.isfile(path), f"missing required archive {name}"
        n = check_one(path, count)
        print(f"PASS zipfile: {name} entries={n} CRC/STORE/order/sizes/headers OK")
        checked += 1
    for fname in os.listdir(d):
        assert not fname.endswith(".part"), f"leftover part file: {fname}"
        assert not fname.endswith(".r11c-bak"), f"leftover backup file: {fname}"
    print(f"R11C CBZ integrity OK: {checked} archives verified")
    return 0


if __name__ == "__main__":
    sys.exit(main())
