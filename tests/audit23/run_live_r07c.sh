#!/usr/bin/env bash
# Controlled host test against the real four sources using the app's Network,
# parser and fetchSeries/fetchPages code. Not a console test.
set -euo pipefail
ROOT="$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)"
export AUDIT23_ROOT="$ROOT"
cd "$ROOT"
HOST_CURL="${HOST_CURL:-$HOME/3ds-tools/host-curl}"
CXX_BIN="${CXX:-g++}"
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT
"$CXX_BIN" -D__3DS__ -std=c++17 -O1 -g -ffunction-sections -fdata-sections \
  -Wl,--gc-sections -Wno-deprecated-declarations -Itests/audit23 -Iinclude \
  -Ithird_party/minizip/include -Ithird_party/stb \
  tests/audit23/flow.cpp source/shared/manga_online.cpp tests/audit03/stb.cpp \
  -I"$HOST_CURL/usr/include/x86_64-linux-gnu" -L"$HOST_CURL/lib" \
  -pthread -lcurl -o "$OUT/flow"
mkdir -p "$OUT/run/romfs:" "$OUT/run/sdmc:/3ds/manga3ds/cache" "$OUT/run/sdmc:/3ds/manga3ds/book"
cp "$ROOT/ca.pem" "$OUT/run/romfs:/ca.pem"
: > "$OUT/run/stats"
(
  cd "$OUT/run"
  AUDIT23_BASE="none" AUDIT23_JPEG="$ROOT/tests/audit10/bands.jpg" AUDIT23_STATS="$OUT/run/stats" \
    timeout 300 "$OUT/flow" live_sources
)
