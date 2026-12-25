#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
CXX=${CXX:-g++}
COMMON=(-std=c++11 -Wall -Wextra -Werror -Iinclude)
"$CXX" "${COMMON[@]}" -O2 tests/r12/test_nocturne_v4_engine.cpp -o "$D/engine"
if [[ $# -ge 1 ]]; then "$D/engine" "$1"; else "$D/engine"; fi
"$CXX" "${COMMON[@]}" -O2 tests/r12/test_nocturne_v4_alloc.cpp -o "$D/alloc"
"$D/alloc"
"$CXX" "${COMMON[@]}" -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer tests/r12/test_nocturne_v4_engine.cpp -o "$D/engine_sanitized"
"$D/engine_sanitized"
