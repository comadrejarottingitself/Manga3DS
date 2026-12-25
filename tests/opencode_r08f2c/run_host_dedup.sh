#!/usr/bin/env bash
# Build and run the R08F2C OPENCODE concurrent fallback dedup regression.
# Host glibc simulation against a local HTTPS fixture (no external network).
# Uses ASan+UBSan. Current unfixed R08F2C is expected to FAIL with image_requests=2.
set -uo pipefail
ROOT="$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)"
cd "$ROOT"
HOST_CURL="${HOST_CURL:-$HOME/3ds-tools/host-curl}"
CXX_BIN="${CXX:-g++}"
OUT="$(mktemp -d)"
SERVER_PID=""
cleanup() {
  if [ -n "$SERVER_PID" ]; then kill "$SERVER_PID" 2>/dev/null || true; wait "$SERVER_PID" 2>/dev/null || true; fi
  rm -rf "$OUT"
}
trap cleanup EXIT

mkdir -p "$OUT/certs" "$OUT/sdmc:/3ds/manga3ds" "$OUT/romfs:"
openssl req -x509 -newkey rsa:2048 -nodes -days 2 \
  -keyout "$OUT/certs/key.pem" -out "$OUT/certs/cert.pem" \
  -subj "/CN=127.0.0.1" \
  -addext "subjectAltName=IP:127.0.0.1" >/dev/null 2>&1 || { echo "openssl cert failed"; exit 2; }
cp "$OUT/certs/cert.pem" "$OUT/romfs:/ca.pem"
: > "$OUT/stats"
python3 tests/opencode_r08f2c/server_dedup.py \
  "$OUT/certs/cert.pem" "$OUT/certs/key.pem" "$OUT/stats" "$OUT/port" \
  tests/audit10/bands.jpg &
SERVER_PID=$!
for _ in $(seq 1 200); do [ -s "$OUT/port" ] && break; sleep 0.02; done
if [ ! -s "$OUT/port" ]; then echo "fixture server did not start"; exit 2; fi
BASE="https://127.0.0.1:$(cat "$OUT/port")"

CURL_INC=""
CURL_LIB=""
if [ -d "$HOST_CURL" ]; then
  CURL_INC="-I$HOST_CURL/usr/include/x86_64-linux-gnu"
  CURL_LIB="-L$HOST_CURL/lib -Wl,-rpath,$HOST_CURL/lib -lcurl"
elif [ -f /opt/devkitpro/portlibs/3ds/include/curl/curl.h ]; then
  CURL_INC="-I/opt/devkitpro/portlibs/3ds/include"
  CURL_LIB="-lcurl"
else
  echo "NOT RUN: no host libcurl headers"; exit 3
fi

# shellcheck disable=SC2086
"$CXX_BIN" -D__3DS__ -std=c++17 -O1 -g -fno-omit-frame-pointer \
  -fsanitize=address,undefined -Wno-deprecated-declarations \
  -Itests/audit23 -Iinclude -Ithird_party/minizip/include -Ithird_party/stb \
  tests/opencode_r08f2c/test_online_dedup.cpp source/shared/manga_online.cpp \
  tests/audit03/stb.cpp $CURL_INC $CURL_LIB -pthread \
  -o "$OUT/test_online_dedup" || { echo "FAIL compile"; exit 2; }

STDERR_LOG="$OUT/stderr.log"
(
  cd "$OUT"
  DEDUP_BASE="$BASE" DEDUP_JPEG="$ROOT/tests/audit10/bands.jpg" \
    DEDUP_STATS="$OUT/stats" timeout 60 "$OUT/test_online_dedup"
) 2>"$STDERR_LOG"
rc=$?
if [ -s "$STDERR_LOG" ]; then echo "--- stderr ---"; cat "$STDERR_LOG"; fi
exit $rc
