#!/bin/bash
set -euo pipefail
ROOT=$(realpath "$(dirname "$0")/../../..");M="$ROOT/third_party/mupdf";L="${MUPDF_HOST_LIB_DIR:-$ROOT/build-tests/native-mupdf}"
test -f "$L/libmupdf.a"
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
cd "$M"
F=(-DFZ_ENABLE_BROTLI=0 -DFZ_ENABLE_JS=0 -DFZ_ENABLE_HTML_ENGINE=0 -DFZ_ENABLE_HTML=0 -DFZ_ENABLE_EPUB=0 -DFZ_ENABLE_FB2=0 -DFZ_ENABLE_MOBI=0 -DFZ_ENABLE_OFFICE=0 -DFZ_ENABLE_TXT=0 -DFZ_ENABLE_SVG=0 -DFZ_ENABLE_DOCX_OUTPUT=0 -DFZ_ENABLE_BARCODE=0 -DTOFU -DTOFU_CJK -ffunction-sections -fdata-sections -O2 -DNDEBUG -DFZ_ENABLE_ICC=0 -DFZ_ENABLE_JPX=0 -Iinclude -Isource/fitz -Ithirdparty/freetype/include -Iscripts/freetype -Ithirdparty/libjpeg -Iscripts/libjpeg -Ithirdparty/lcms2/include -DHAVE_LCMS2MT -DLCMS2MT_PREFIX=lcms2mt_ -Ithirdparty/zlib -Ithirdparty/jbig2dec -Ithirdparty/openjpeg/src/lib/openjp2 -DOPJ_STATIC -DOPJ_HAVE_INTTYPES_H -DOPJ_HAVE_STDINT_H)
cc "${F[@]}" -fsanitize=address,undefined -fno-omit-frame-pointer -c source/fitz/filter-dct.c -o "$d/dct.o"
cc -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude -ffunction-sections -fdata-sections "$ROOT/tests/deepness/jpeg-stream/test.c" "$d/dct.o" "$L/libmupdf.a" "$L/libmupdf-third.a" -Wl,--gc-sections -lm -o "$d/probe"
ASAN_OPTIONS=detect_leaks=0 "$d/probe" "$ROOT/tests/fixtures/jpeg-scan/"*.jpg >"$d/actual.txt" 2>"$d/stderr"
diff -u "$ROOT/tests/deepness/jpeg-stream/expected.txt" "$d/actual.txt"
echo "PASS $(wc -l < "$d/actual.txt") actual JPEG stream results match prior decoder with valid and truncated files, chunks 1..65536, 3 scales"
