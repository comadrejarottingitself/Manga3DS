#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
mkdir "$d/files"
g++ -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude tests/r14/test_updater.cpp source/shared/manga_updater.cpp -lcurl -lcrypto -o "$d/test"
ASAN_OPTIONS=detect_leaks=0 "$d/test" "$d/files" "$@"
