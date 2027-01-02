#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
python3 tests/extract_test_function.py source/menus/paged_list_menu.cpp 'void PagedListMenu::ReleaseRows(' > "$d/release-rows.inc"
python3 tests/extract_test_function.py source/menus/chapter_menu.cpp 'void ChapterMenu::ReleaseBeforeLeave(' > "$d/release-chapter.inc"
${CXX:-g++} -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I"$d" tests/deepness/cbz-chapter-menu-release/test.cpp -o "$d/probe"
ASAN_OPTIONS=detect_leaks=0 "$d/probe"
