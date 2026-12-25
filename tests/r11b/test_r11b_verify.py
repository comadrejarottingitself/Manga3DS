#!/usr/bin/env python3
"""Verify CBZ archives produced by the R11B C++ host test suite.

For every <name>.cbz with a matching <name>.manifest:
  - opens with Python zipfile and z.testzip() reports no CRC error
  - entry count, entry order and names match the manifest exactly
  - every entry uses STORE (method 0)
  - every uncompressed size matches the manifest
  - raw local file headers appear sequentially in the same order
Also checks required archives exist and that no .part leftovers remain.
"""
import glob
import os
import sys
import zipfile

REQUIRED = {
    "r11b_coalesce.cbz": 4,
    "r11b_large.cbz": 2,
    "r11b_regression.cbz": 19,
    "r11b_inline.cbz": 12,
    "r11b_concurrent.cbz": 40,
    "r11b_bigl.cbz": 4,
}


def check_one(cbz_path):
    with open(cbz_path + ".manifest", "r", encoding="utf-8") as f:
        manifest = []
        for line in f:
            line = line.strip()
            if not line:
                continue
            name, size = line.rsplit(" ", 1)
            manifest.append((name, int(size)))
    assert manifest, f"empty manifest for {cbz_path}"
    with zipfile.ZipFile(cbz_path, "r") as z:
        assert z.testzip() is None, f"CRC failure in {cbz_path}"
        infos = z.infolist()
        assert len(infos) == len(manifest), f"{cbz_path}: {len(infos)} != {len(manifest)}"
        for i, info in enumerate(infos):
            want_name, want_size = manifest[i]
            assert info.filename == want_name, f"{cbz_path} entry {i}: {info.filename} != {want_name}"
            assert info.compress_type == zipfile.ZIP_STORED, f"{cbz_path} entry {i} not STORE"
            assert info.file_size == want_size, f"{cbz_path} entry {i} size {info.file_size} != {want_size}"
            assert info.compress_size == want_size
            data = z.read(info)
            assert len(data) == want_size
            # Each test page must carry a valid image boundary marker.
            assert data[:4] == b"\x89PNG" or data[:3] == b"\xff\xd8\xff", \
                f"{cbz_path} entry {i} not an image"
        assert z.comment == b""
    # Raw local headers must be sequential, STORE, same names/sizes.
    with open(cbz_path, "rb") as f:
        raw = f.read()
    pos = 0
    for i, (want_name, want_size) in enumerate(manifest):
        assert raw[pos:pos + 4] == b"PK\x03\x04", f"{cbz_path}: local header {i} missing at {pos}"
        method = int.from_bytes(raw[pos + 8:pos + 10], "little")
        size = int.from_bytes(raw[pos + 18:pos + 22], "little")
        nlen = int.from_bytes(raw[pos + 26:pos + 28], "little")
        elen = int.from_bytes(raw[pos + 28:pos + 30], "little")
        name = raw[pos + 30:pos + 30 + nlen].decode()
        assert method == 0, f"{cbz_path}: local header {i} not STORE"
        assert size == want_size and name == want_name, f"{cbz_path}: local header {i} mismatch"
        pos += 30 + nlen + elen + size
    assert raw[pos:pos + 4] == b"PK\x01\x02", f"{cbz_path}: central directory missing"
    assert len(raw) >= 22, f"{cbz_path}: too short for EOCD"
    eocd = raw[-22:]
    assert eocd[:4] == b"PK\x05\x06", f"{cbz_path}: bad EOCD signature"
    cd_entries = int.from_bytes(eocd[8:10], "little")
    cd_size = int.from_bytes(eocd[12:16], "little")
    cd_off = int.from_bytes(eocd[16:20], "little")
    assert cd_entries == len(manifest), f"{cbz_path}: EOCD entries {cd_entries} != {len(manifest)}"
    assert cd_off == pos, f"{cbz_path}: central dir offset {cd_off} != {pos}"
    assert cd_off + cd_size + 22 == len(raw), f"{cbz_path}: trailing bytes or wrong CD size"
    # Parse each central directory entry: names, method, local offset, sizes.
    cpos = cd_off
    local_positions = []
    for i in range(len(manifest)):
        assert raw[cpos:cpos + 4] == b"PK\x01\x02", f"{cbz_path}: CD entry {i} missing"
        method = int.from_bytes(raw[cpos + 10:cpos + 12], "little")
        crc = int.from_bytes(raw[cpos + 16:cpos + 20], "little")
        csize = int.from_bytes(raw[cpos + 20:cpos + 24], "little")
        usize = int.from_bytes(raw[cpos + 24:cpos + 28], "little")
        nlen = int.from_bytes(raw[cpos + 28:cpos + 30], "little")
        elen = int.from_bytes(raw[cpos + 30:cpos + 32], "little")
        clen = int.from_bytes(raw[cpos + 32:cpos + 34], "little")
        loff = int.from_bytes(raw[cpos + 42:cpos + 46], "little")
        name = raw[cpos + 46:cpos + 46 + nlen].decode()
        want_name, want_size = manifest[i]
        assert method == 0 and name == want_name, f"{cbz_path}: CD entry {i} method/name mismatch"
        assert csize == want_size and usize == want_size, f"{cbz_path}: CD entry {i} size mismatch"
        local_positions.append((loff, name, want_size, crc))
        cpos += 46 + nlen + elen + clen
    assert cpos == cd_off + cd_size, f"{cbz_path}: central directory size mismatch"
    # Local offsets in the CD must match each local header position.
    lpos = 0
    for loff, name, want_size, crc in local_positions:
        assert loff == lpos, f"{cbz_path}: CD offset {loff} != local pos {lpos}"
        nlen = int.from_bytes(raw[lpos + 26:lpos + 28], "little")
        elen = int.from_bytes(raw[lpos + 28:lpos + 30], "little")
        lcrc = int.from_bytes(raw[lpos + 14:lpos + 18], "little")
        assert lcrc == crc, f"{cbz_path}: local/CD CRC mismatch for {name}"
        lpos += 30 + nlen + elen + want_size
    assert lpos == cd_off
    return len(manifest)


def main():
    d = sys.argv[1] if len(sys.argv) > 1 else "/tmp"
    checked = 0
    seen = set()
    for cbz in sorted(glob.glob(os.path.join(d, "r11b_*.cbz"))):
        base = os.path.basename(cbz)
        seen.add(base)
        n = check_one(cbz)
        print(f"PASS zipfile: {base} entries={n} CRC/STORE/order/sizes/headers OK")
        checked += 1
    for name, count in REQUIRED.items():
        assert name in seen, f"required CBZ missing: {name}"
        assert check_one(os.path.join(d, name)) == count, f"{name} wrong entry count"
    parts = glob.glob(os.path.join(d, "*.part"))
    assert not parts, f"leftover .part files: {parts}"
    assert checked >= len(REQUIRED)
    print(f"R11B VERIFY: {checked} CBZ archives + {len(REQUIRED)} required checks PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
