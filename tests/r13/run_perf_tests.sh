#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
ROOT=$PWD
D=$(mktemp -d);trap 'rm -rf "$D"' EXIT
CXX=${CXX:-g++}
extract(){ python - "$1/include/manga_canvas.inc" "$2/canvas-under-test.inc" <<'PY'
from pathlib import Path
import sys
s=Path(sys.argv[1]).read_text()
Path(sys.argv[2]).write_text(s[:s.index('// UTF-8 safe helpers')])
PY
}
mkdir "$D/candidate"; extract "$ROOT" "$D/candidate"
"$CXX" -std=c++11 -O2 -Iinclude tests/r13/test_exit_guard.cpp -o "$D/exit"; "$D/exit"
"$CXX" -std=c++11 -O2 -Iinclude -I"$D/candidate" tests/r13/bench_nocturne.cpp -o "$D/candidate/bench"
# One interleaved comparison against exact v0.2.0 from the supplied checkout.
if [[ $# -ge 1 ]]; then
 B=$(realpath "$1");mkdir "$D/baseline";extract "$B" "$D/baseline"
 "$CXX" -std=c++11 -O2 -I"$B/include" -I"$D/baseline" tests/r13/bench_nocturne.cpp -o "$D/baseline/bench"
 for n in 1 2 3; do
  echo "baseline $n";"$D/baseline/bench" | tee "$D/old.$n"
  echo "candidate $n";"$D/candidate/bench" | tee "$D/new.$n"
  diff <(grep framebuffer_digest "$D/old.$n") <(grep framebuffer_digest "$D/new.$n")
 done
else "$D/candidate/bench"; fi
"$CXX" -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude -I"$D/candidate" tests/r13/bench_nocturne.cpp -o "$D/san"
ASAN_OPTIONS=detect_leaks=0 "$D/san"
