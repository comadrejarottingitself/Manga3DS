#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
python3 tests/extract_test_function.py source/menus/chapter_menu.cpp 'void ChapterMenu::BuildEntries(' > "$d/under-test.inc"
${CXX:-g++} -std=c++11 -O1 -g -DMANGA_NETWORK_BUFFER_TEST -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I"$d" -Iinclude tests/deepness/cbz-chapter-menu/test.cpp -o "$d/probe"
ASAN_OPTIONS=detect_leaks=0 "$d/probe"
