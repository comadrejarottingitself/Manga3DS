#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
common=(-std=c++17 -D__3DS__ -O1 -g -ffunction-sections -fdata-sections -fno-omit-frame-pointer -Itests/audit23 -Iinclude)
sources=(tests/r14_reader_perf/context_worker.cpp source/formats/common/pdf_view_utils.cpp)
g++ "${common[@]}" -fsanitize=address,undefined "${sources[@]}" -pthread -Wl,--gc-sections -o "$d/worker"
ASAN_OPTIONS=detect_leaks=0 "$d/worker"
g++ "${common[@]}" -fsanitize=thread "${sources[@]}" -pthread -Wl,--gc-sections -o "$d/worker_tsan"
"$d/worker_tsan"
