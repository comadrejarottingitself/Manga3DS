#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
lib=$PWD/build-tests/native-mupdf
test -f "$lib/libmupdf-third.a" || bash tests/build_native_mupdf.sh
python3 tests/extract_test_function.py source/formats/cbz/cbz_worker.cpp 'bool BuildCbzSlotFromPage(' >"$d/slot.inc"
mini=third_party/mupdf/thirdparty/zlib/contrib/minizip
for f in unzip ioapi; do gcc -c "$mini/$f.c" -o "$d/$f.o"; done
flags=(-std=c++17 -O1 -ffunction-sections -fdata-sections -Ithird_party/mupdf/include -Itests/stubs -Iinclude -Ithird_party/stb -I"$d" -I"$mini/..")
g++ "${flags[@]}" -fno-exceptions -fno-rtti -D__3DS__ -Wno-deprecated-declarations -c source/formats/cbz/cbz_decode.cpp -o "$d/decode.o"
g++ "${flags[@]}" -DMANGA3DS_ONLINE -c source/formats/cbz/cbz_archive.cpp -o "$d/archive.o"
g++ "${flags[@]}" tests/r02/cache.cpp source/formats/common/{zip_read_utils,xml_parse_utils,jpeg_scan_utils,pdf_view_utils,fixed_layout_surface}.cpp "$d"/*.o "$lib/libmupdf.a" "$lib/libmupdf-third.a" -Wl,--gc-sections -lexpat -lz -lm -o "$d/cache"
"$d/cache"
