#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
mkdir "$d/out"
python3 - "$d/cover.rgb" <<'PY'
import sys
# Original synthetic nonrepresentational cover fixture, in raw RGB.
with open(sys.argv[1],"wb") as f:
    f.write(bytes((x*3+y*2+c*35)%256 for y in range(130) for x in range(92) for c in range(3)))
PY
g++ -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -DTEST_PAINT_ALTERNATE -Iinclude -Itests tests/r12/render_nocturne_v4.cpp -o "$d/probe"
ASAN_OPTIONS=detect_leaks=0 "$d/probe" "$d/out" "$d/cover.rgb"
