#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/test_build.sh"

WORKDIR="$TEST_OUTDIR/cbz-archive"
mkdir -p "$WORKDIR"
export TEST_CBZ_ARCHIVE_PATH="$WORKDIR/sample.cbz"
export TEST_CBZ_INVALID_PATH="$WORKDIR/not-a-zip.cbz"

python3 - "$TEST_CBZ_ARCHIVE_PATH" "$TEST_CBZ_INVALID_PATH" <<'PYFIXTURE'
import sys
import zipfile

# Deliberately shuffled ZIP order; payloads identify the entry read by offset.
names = [
    "Chapter 10/1.png", "Chapter 2/10.png", "Chapter 5/1.png",
    "Chapter 02/1.png", "Chapter 2/02.png", "Chapter 2/2.png",
    "./002-page.PNG", "001-cover.jpg", "folder/../010-last.JPEG",
    "nested\\003-middle.jpg", "Volume 2/1.png", "Volume 1/Chapter 10/1.png",
    "Volume 1/Chapter 2/1.png", "number1000000000000000000000.png",
    "number999999999999999999999.png", "number10.png", "number9.png",
    "zero00.png", "zero0.png",
]
with zipfile.ZipFile(sys.argv[1], "w", compression=zipfile.ZIP_DEFLATED) as zf:
    for name in names:
        normalized = name.replace("\\", "/")
        while normalized.startswith("./"):
            normalized = normalized[2:]
        zf.writestr(name, normalized.encode("ascii"))
    zf.writestr("notes.txt", bytes(i % 251 for i in range(256 * 1024)))
    zf.writestr("__MACOSX/", b"")
    zf.writestr("ComicInfo.xml", b'<ComicInfo><Page Image="3" Bookmark="Outside pages"/><Pages>'
                b'<Page Image="-1" Bookmark="Invalid index"/>'
                b'<Page Image="4" Bookmark=""/>'
                b'<Page Bookmark="Missing index"/>'
                b'<Page Image="abc" Bookmark="invalid text"/>'
                b'<Page Image="1oops" Bookmark="trailing junk"/>'
                b'<Page Image="4294967296" Bookmark="integer overflow"/>'
                b'<Page Image="9223372036854775808" Bookmark="long overflow"/>'
                b'<Page Image="8192" Bookmark="out of range"/>'
                b'<Page Image=" " Bookmark="blank"/>'
                b'<Page Image="  +006 " Bookmark="Chapter five"/>'
                b'<Page Image="0" Bookmark="Cover"/>'
                b'</Pages></ComicInfo>')
# Valid ZIP structure but one altered stored byte: only CRC verification
# can distinguish it from a successful read.
import struct
crcfile=sys.argv[1]+'.crc'
with zipfile.ZipFile(crcfile,'w',compression=zipfile.ZIP_STORED) as zf:
    zf.writestr('001.jpg', b'crc-protected-test-payload')
with open(crcfile,'r+b') as f:
    hdr=f.read(30)
    name_len,extra_len=struct.unpack_from('<HH',hdr,26)
    f.seek(30+name_len+extra_len+3)
    v=f.read(1);f.seek(-1,1);f.write(bytes([v[0]^0xff]))
metadata=b'<ComicInfo><Pages><Page Image="0" Bookmark="Cover"/><Page Image="2" Bookmark="Third"/></Pages></ComicInfo>'
for suffix, xml in [('.metaxml',metadata[:-12]),('.metacrc',metadata),
                    ('.metaheap',metadata.replace(b'<Pages>',b'<!--'+b'x'*(200*1024)+b'--><Pages>'))]:
    file=sys.argv[1]+suffix
    with zipfile.ZipFile(file,'w',compression=zipfile.ZIP_STORED) as zf:
        for i in range(3): zf.writestr(f'{i:03}.png',b'fixture')
        zf.writestr('ComicInfo.xml',xml)
    if suffix=='.metacrc':
        with open(file,'rb') as f: data=f.read()
        assert data.count(b'Cover')==1
        with open(file,'wb') as f: f.write(data.replace(b'Cover',b'C0ver'))
with zipfile.ZipFile(sys.argv[1]+'.case','w',compression=zipfile.ZIP_STORED) as zf:
    zf.writestr('001.JPG', b'UPPER')
    zf.writestr('001.jpg', b'lower')
with open(sys.argv[2], 'wb') as invalid:
    invalid.write(b'not a ZIP archive')
for suffix, names in [
    ('.entries', (f'{i:05}.txt' for i in range(16385))),
    ('.pages', (f'{i:05}.jpg' for i in range(8193))),
    ('.names', (f'{i:05}-'+('a'*995)+'.jpg' for i in range(1100))),
    ('.long', ['001.jpg', ('b'*1024)+'.jpg']),
]:
    with zipfile.ZipFile(sys.argv[1]+suffix, 'w', compression=zipfile.ZIP_STORED) as zf:
        for name in names:
            zf.writestr(name, b'x')
PYFIXTURE

# Build the vendored minizip for the host instead of silently skipping the
# regression when only the cross-compiled 3DS library is installed.
MINIZIP="$TEST_ROOT/third_party/mupdf/thirdparty/zlib/contrib/minizip"
for name in unzip ioapi; do
  "$CC_BIN" ${CFLAGS:-} -c "$MINIZIP/$name.c" -o "$WORKDIR/$name.o"
done

# Count read calls at the real ZIP boundary without a production test hook.
"$CXX_BIN" -std=c++11 ${CXXFLAGS:-} -I"$TEST_ROOT/include" -I"$TEST_ROOT/tests/stubs" \
  -I"$MINIZIP/.." \
  -DunzReadCurrentFile=CountedUnzReadCurrentFile \
  -c "$TEST_ROOT/source/formats/common/zip_read_utils.cpp" -o "$WORKDIR/zip_read.o"
"$CXX_BIN" -std=c++11 ${CXXFLAGS:-} -I"$TEST_ROOT/include" -I"$TEST_ROOT/tests/stubs" \
  -I"$MINIZIP/.." -DunzOpen2=CountedUnzOpen2 -DunzGetCurrentFileInfo=CountedUnzGetCurrentFileInfo -DMANGA3DS_ONLINE \
  -c "$TEST_ROOT/source/formats/cbz/cbz_archive.cpp" -o "$WORKDIR/cbz_archive.o"

build_test test_cbz_archive \
  "$TEST_ROOT/tests/test_cbz_archive.cpp" \
  "$WORKDIR/cbz_archive.o" \
  "$WORKDIR/zip_read.o" \
  "$TEST_ROOT/source/formats/common/xml_parse_utils.cpp" \
  "$WORKDIR/unzip.o" "$WORKDIR/ioapi.o" \
  --expat -lz
