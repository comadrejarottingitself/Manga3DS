#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
python3 tests/extract_test_function.py include/manga_home.inc 'static void restoreResumeGrid(' > "$d/resume-under-test.inc"
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I"$d" tests/r13/test_resume_grid.cpp -o "$d/test"
ASAN_OPTIONS=detect_leaks=0 "$d/test"
