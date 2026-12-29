#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d="$(mktemp -d)"
trap 'rm -rf "$d"' EXIT
common=(-std=c++17 -O1 -g -fno-omit-frame-pointer -Itests/audit23 -Iinclude -Ithird_party/stb)
g++ "${common[@]}" -fsanitize=address,undefined tests/r14_stream/online_lifecycle.cpp tests/audit03/stb.cpp -pthread -lcurl -o "$d/online"
ASAN_OPTIONS=detect_leaks=0 "$d/online" tests/audit10/bands.jpg
g++ "${common[@]}" -fsanitize=undefined tests/audit14/reopen.cpp tests/audit03/stb.cpp -pthread -lcurl -o "$d/reopen"
"$d/reopen"
