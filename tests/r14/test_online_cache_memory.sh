#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
if grep -q "bool StoreReceived(" source/shared/manga_online.cpp; then
 exec bash tests/r14/test_shared_cache.sh
fi
BASE=${1:-../R17}; EXTRACT="$BASE/tests/extract_test_function.py"
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
python3 "$EXTRACT" "$BASE/source/shared/manga_online.cpp" 'bool StoreCacheLocked(' > "$d/before.inc"
python3 "$EXTRACT" source/shared/manga_online.cpp 'bool StoreCacheLocked(' > "$d/after.inc"
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I"$d" tests/r14/test_online_cache_memory.cpp -o "$d/test"
ASAN_OPTIONS=detect_leaks=0 "$d/test"
