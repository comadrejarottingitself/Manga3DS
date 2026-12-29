#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
# Instrument the same thread/mutex host shim without changing production.
sed 's/inline void LightLock_Init(LightLock \*) {}/inline std::atomic<int> hostLockInitCount{0};\ninline void LightLock_Init(LightLock *) {++hostLockInitCount;}/' tests/audit23/3ds.h >"$d/3ds.h"
printf '\ninline void APT_CheckNew3DS(bool *v){*v=true;}\n' >>"$d/3ds.h"
common=(-std=c++17 -D__3DS__ -O1 -g -ffunction-sections -fdata-sections -fno-omit-frame-pointer -I"$d" -Itests/audit23 -Ithird_party/mupdf/include -Iinclude)
sources=(tests/r14_reader_perf/locks.cpp source/formats/mupdf/mupdf_common.cpp)
g++ "${common[@]}" -fsanitize=address,undefined "${sources[@]}" -pthread -Wl,--gc-sections -o "$d/locks"
ASAN_OPTIONS=detect_leaks=0 "$d/locks"
g++ "${common[@]}" -fsanitize=thread "${sources[@]}" -pthread -Wl,--gc-sections -o "$d/locks_tsan"
"$d/locks_tsan"
