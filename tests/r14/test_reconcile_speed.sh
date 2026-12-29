#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
base=${1:-../R11/include/manga_migration.h}
python3 tests/extract_test_function.py "$base" 'inline bool ReconcileLegacy(' | sed 's/ReconcileLegacy(/ReconcileLegacyBefore(/' > "$d/before.inc"
python3 tests/extract_test_function.py "$base" 'inline bool LoadOrMigrate(' | sed 's/LoadOrMigrate(/LoadOrMigrateBefore(/;s/ReconcileLegacy(/ReconcileLegacyBefore(/' >> "$d/before.inc"
g++ -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude -I"$d" tests/r14/test_reconcile_speed.cpp -o "$d/probe"
ASAN_OPTIONS=detect_leaks=0 "$d/probe"
g++ -std=c++11 -O2 -Iinclude -I"$d" tests/r14/test_reconcile_speed.cpp -o "$d/bench"
"$d/bench"
