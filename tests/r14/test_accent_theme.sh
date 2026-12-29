#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
g++ -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude tests/r14/test_accent_theme.cpp -o "$d/t"
ASAN_OPTIONS=detect_leaks=0 "$d/t"
