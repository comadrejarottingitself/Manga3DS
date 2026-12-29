#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
python3 tests/extract_test_function.py source/app/app_views.cpp 'void App::ShowBookInfoView(' > "$d/show-under-test.inc"
python3 tests/extract_test_function.py source/app/app_menu_frames.cpp 'void App::RunBookInfoFrame(' > "$d/run-under-test.inc"
g++ -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Itests/stubs -Iinclude -I"$d" tests/r14/test_bookinfo_entry.cpp -o "$d/probe"
ASAN_OPTIONS=detect_leaks=0 "$d/probe"
if [[ -n ${1:-} ]]; then
 python3 tests/extract_test_function.py "$1/source/app/app_views.cpp" 'void App::ShowBookInfoView(' > "$d/show-under-test.inc"
 python3 tests/extract_test_function.py "$1/source/app/app_menu_frames.cpp" 'void App::RunBookInfoFrame(' > "$d/run-under-test.inc"
 g++ -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Itests/stubs -Iinclude -I"$d" tests/r14/test_bookinfo_entry.cpp -o "$d/baseline"
 ASAN_OPTIONS=detect_leaks=0 "$d/baseline" baseline
fi
