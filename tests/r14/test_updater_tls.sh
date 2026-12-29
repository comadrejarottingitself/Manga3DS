#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
g++ -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude tests/r14/test_updater_tls.cpp source/shared/manga_updater.cpp -Wl,--wrap=curl_easy_perform -lcurl -lcrypto -o "$d/test"
ASAN_OPTIONS=detect_leaks=0 PYTHONDONTWRITEBYTECODE=1 python3 tests/r14/test_updater_tls.py "$d/test"
