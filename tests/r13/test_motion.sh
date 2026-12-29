#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
python - "$d/motion-under-test.inc" <<'PY'
from pathlib import Path
import sys
s=Path('include/manga_nocturne_common.inc').read_text()
a=s.index('static int nvMotionMode')
b=s.index('static void nvDots')
Path(sys.argv[1]).write_text(s[a:b].replace('(uint32_t)osGetTime()','(uint32_t)osGetTime()'))
PY
g++ -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I"$d" tests/r13/test_motion.cpp -o "$d/t"
ASAN_OPTIONS=detect_leaks=0 "$d/t"
