#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
python3 tests/extract_test_function.py source/formats/cbz/cbz_archive.cpp 'static int ComicInfoImageIndex(' > "$d/under-test.inc"
${CXX:-g++} -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I"$d" tests/deepness/cbz-comicinfo-number/test.cpp -o "$d/probe"
ASAN_OPTIONS=detect_leaks=0 "$d/probe"
