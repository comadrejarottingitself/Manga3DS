#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
BASE=$(realpath "${1:-../R19}"); W=$PWD; d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
srcRoot="$BASE"; [[ -d "$W/include" ]] && srcRoot="$W"
M="$BASE/third_party/mupdf/thirdparty/zlib/contrib/minizip"
for name in unzip ioapi; do gcc -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -c "$M/$name.c" -o "$d/$name.o"; done
python3 tests/r14/test_webp_cbz_fixture.py "$d/fixtures"
for variant in baseline candidate noco; do
 flags=(-DM3_COVER_CODECS); src="$W/source/formats/cbz/cbz_archive.cpp"; lib=(-l:libwebp.so.7)
 if [[ $variant == baseline ]];then flags+=(-DQA_BASELINE);src="$BASE/source/formats/cbz/cbz_archive.cpp";fi
 if [[ $variant == noco ]];then flags=();lib=();fi
 g++ -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie "${flags[@]}" -I"$W/include" -I"$BASE/include" -I"$BASE/third_party/stb" -I"$BASE/third_party/covers/webp" -I"$M/.." tests/r14/test_webp_cbz.cpp "$src" "$BASE/source/formats/cbz/cbz_decode.cpp" "$BASE/source/formats/common/zip_read_utils.cpp" "$BASE/source/formats/common/xml_parse_utils.cpp" "$BASE/source/formats/common/pdf_view_utils.cpp" "$BASE/source/formats/common/fixed_layout_surface.cpp" "$BASE/source/core/stb_image_impl.cpp" "$d/unzip.o" "$d/ioapi.o" -lexpat -lz "${lib[@]}" -o "$d/test-$variant"
 ASAN_OPTIONS=detect_leaks=0 "$d/test-$variant" "$d/fixtures"
done
