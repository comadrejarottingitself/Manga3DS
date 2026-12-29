#!/bin/bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SOURCE_ROOT="${DARK_LOADING_SOURCE_ROOT:-$ROOT}"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
for signature in 'struct ScopedTextRenderState ' 'void DrawCbzWaitingScreens(' 'void DrawBookViewLoading(';do
 python3 "$ROOT/tests/extract_test_function.py" "$SOURCE_ROOT/source/formats/cbz/cbz_view.cpp" "$signature" >>"$d/dark_loading_under_test.inc"
 [[ "$signature" != 'struct ScopedTextRenderState ' ]] || echo ';' >>"$d/dark_loading_under_test.inc"
done
g++ -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I"$ROOT/include" -I"$d" "$SOURCE_ROOT/tests/r14/test_dark_loading.cpp" -o "$d/t"
ASAN_OPTIONS=detect_leaks=0 "$d/t"
