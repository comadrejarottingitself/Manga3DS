#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
base=${1:-../R10/include/manga_home.inc}
python3 tests/extract_test_function.py "$base" 'List groupReliable(' | sed 's/List groupReliable(/List groupReliableBefore(/' > "$d/before.inc"
python3 tests/extract_test_function.py include/manga_home.inc 'List groupReliable(' > "$d/after.inc"
python3 tests/extract_test_function.py include/manga_home.inc 'void rememberAlternate(' > "$d/common.inc"
python3 tests/extract_test_function.py include/manga_home.inc 'bool isReliablePair(' >> "$d/common.inc"
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude -I"$d" tests/r14/test_group_saved.cpp -o "$d/probe"
ASAN_OPTIONS=detect_leaks=0 "$d/probe"
g++ -std=c++17 -O2 -Iinclude -I"$d" tests/r14/test_group_saved.cpp -o "$d/bench"
"$d/bench"
