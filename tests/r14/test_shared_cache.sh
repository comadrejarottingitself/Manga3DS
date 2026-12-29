#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d); trap 'rm -rf "$d"' EXIT
flags=(-std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude -Ithird_party/stb -Ithird_party/covers/webp)
g++ "${flags[@]}" -D__3DS__ -Itests/audit23 -c tests/r14/test_shared_cache.cpp -o "$d/test.o"
for f in source/formats/cbz/cbz_decode.cpp source/formats/common/pdf_view_utils.cpp source/formats/common/fixed_layout_surface.cpp source/core/stb_image_impl.cpp;do g++ "${flags[@]}" -DM3_COVER_CODECS -c "$f" -o "$d/$(basename "$f").o";done
g++ "${flags[@]}" "$d"/*.o -pthread -lcurl -l:libwebp.so.7 -o "$d/test"
ASAN_OPTIONS=detect_leaks=0 "$d/test" tests/audit10/bands.jpg
