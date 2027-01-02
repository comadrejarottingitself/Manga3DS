#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
base=${1:-../R14/include/manga_home.inc}
python3 tests/extract_test_function.py "$base" 'List groupedHistory(' | sed 's/List groupedHistory(/List groupedHistoryBefore(/' > "$d/before.inc"
python3 tests/extract_test_function.py "$base" 'List history12(' | sed 's/history12(/history12Before(/;s/groupedHistory(/groupedHistoryBefore(/' >> "$d/before.inc"
printf '#include "shared/shelf_group_index.h"\n' > "$d/after.inc"
python3 tests/extract_test_function.py include/manga_home.inc 'List groupedHistory(' >> "$d/after.inc"
python3 tests/extract_test_function.py include/manga_home.inc 'List history12(' >> "$d/after.inc"
python3 tests/extract_test_function.py include/manga_home.inc 'bool isReliablePair(' > "$d/common.inc"
g++ ${HISTORY_EXTRA_FLAGS:-} -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude -I"$d" tests/r14/test_history_speed.cpp -o "$d/probe"
ASAN_OPTIONS=detect_leaks=0 "$d/probe"
g++ ${HISTORY_EXTRA_FLAGS:-} -std=c++11 -O2 -Iinclude -I"$d" tests/r14/test_history_speed.cpp -o "$d/bench"
"$d/bench"
