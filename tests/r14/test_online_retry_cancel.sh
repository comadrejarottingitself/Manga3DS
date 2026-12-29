#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
base=${1:-../R18}
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
mkdir -p "$d/baseline/source/shared" "$d/baseline/tests/r14"
cp "$base/source/shared/manga_online.cpp" "$d/baseline/source/shared/"
cp tests/r14/test_online_retry_cancel.cpp "$d/baseline/tests/r14/"
for variant in baseline candidate;do
 src=tests/r14/test_online_retry_cancel.cpp
 [[ $variant == baseline ]] && src="$d/baseline/$src"
 g++ -D__3DS__ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Itests/audit23 -Iinclude -Ithird_party/stb "$src" tests/audit03/stb.cpp -pthread -lcurl -o "$d/probe-$variant"
 PYTHONDONTWRITEBYTECODE=1 python3 tests/r14/test_online_retry_cancel.py "$d/probe-$variant" "$variant"
done
