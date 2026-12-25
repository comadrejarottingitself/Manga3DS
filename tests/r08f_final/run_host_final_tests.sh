#!/usr/bin/env bash
# R08F-FINAL host tests: F1 fallback release, F2 telemetry, F3/F4/F5
# persistence/index integration, writer concurrency with ASan+UBSan and TSan.
# Local HTTPS fixture only; no external network.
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
fail=0
declare -a RESULTS=()
record() { RESULTS+=("$1|$2|$3"); printf '%-44s %-8s %s\n' "$1" "$2" "$3"; [[ "$2" == "FAIL" ]] && fail=1; return 0; }
run_step() {
  local name="$1"; shift
  local log="$OUT/$name.log"
  if "$@" >"$log" 2>&1; then record "$name" PASS "$(tail -n 1 "$log")";
  else record "$name" FAIL "exit=$? (see output)"; tail -n 25 "$log"; fi
}

SAN="-fsanitize=address,undefined -fno-omit-frame-pointer -g -O0"
COMMON="-D__3DS__ -std=c++17 -w -Itests/audit23 -Iinclude -Ithird_party/minizip/include -Ithird_party/stb"

mkdir -p "$OUT/certs" "$OUT/work/sdmc:/3ds/manga3ds" "$OUT/work/romfs:" \
         "$OUT/f2/sdmc:/3ds/manga3ds" "$OUT/f2/romfs:" \
         "$OUT/f1/sdmc:/3ds/manga3ds" "$OUT/f1/romfs:"
openssl req -x509 -newkey rsa:2048 -nodes -days 2 \
  -keyout "$OUT/certs/key.pem" -out "$OUT/certs/cert.pem" \
  -subj "/CN=127.0.0.1" -addext "subjectAltName=IP:127.0.0.1" >/dev/null 2>&1 || { echo "openssl cert failed"; exit 2; }
cp "$OUT/certs/cert.pem" "$OUT/f2/romfs:/ca.pem"
cp "$OUT/certs/cert.pem" "$OUT/f1/romfs:/ca.pem"
: > "$OUT/stats"
python3 tests/r08f_final/server_final.py "$OUT/certs/cert.pem" "$OUT/certs/key.pem" \
  "$OUT/stats" "$OUT/port" tests/audit10/bands.jpg &
SERVER_PID=$!
for _ in $(seq 1 200); do [ -s "$OUT/port" ] && break; sleep 0.02; done
if [ ! -s "$OUT/port" ]; then echo "fixture server did not start"; exit 2; fi
BASE="https://127.0.0.1:$(cat "$OUT/port")"

# 1. Writer concurrency/queue (ASan+UBSan and TSan).
if $CXX_BIN $COMMON $SAN tests/r08f_final/test_persist_writer.cpp -pthread -o "$OUT/w_san" 2>"$OUT/w_san.cc"; then
  run_step r08f_persist_writer_asan_ubsan "$OUT/w_san"
else
  record r08f_persist_writer_asan_ubsan FAIL "compile"; tail -n 20 "$OUT/w_san.cc"
fi
if $CXX_BIN $COMMON -fsanitize=thread -g -O0 tests/r08f_final/test_persist_writer.cpp -pthread -o "$OUT/w_tsan" 2>"$OUT/w_tsan.cc"; then
  run_step r08f_persist_writer_tsan "$OUT/w_tsan"
else
  record r08f_persist_writer_tsan FAIL "compile"; tail -n 20 "$OUT/w_tsan.cc"
fi

# 2. Real manga.cpp integration: F3/F4/F5.
if $CXX_BIN $COMMON $SAN tests/r08f_final/test_progress_persist.cpp \
    source/shared/manga_online.cpp tests/audit03/stb.cpp \
    -I"$HOST_CURL/usr/include/x86_64-linux-gnu" -L"$HOST_CURL/lib" -pthread -lcurl \
    -o "$OUT/prog" 2>"$OUT/prog.cc"; then
  log="$OUT/prog.log"
  if (cd "$OUT/work" && timeout 60 "$OUT/prog") >"$log" 2>&1; then
    record r08f_f3_f4_f5_integration PASS "$(tail -n 1 "$log")"
  else
    record r08f_f3_f4_f5_integration FAIL "exit=$?"; tail -n 25 "$log"
  fi
else
  record r08f_f3_f4_f5_integration FAIL "compile"; tail -n 20 "$OUT/prog.cc"
fi

# 3. F2 telemetry on real Adjacent15 (dropped + completed).
if $CXX_BIN $COMMON $SAN tests/r08f_final/test_f2_telemetry.cpp \
    source/shared/manga_online.cpp tests/audit03/stb.cpp \
    -I"$HOST_CURL/usr/include/x86_64-linux-gnu" -L"$HOST_CURL/lib" -pthread -lcurl \
    -o "$OUT/f2_bin" 2>"$OUT/f2.cc"; then
  log="$OUT/f2.log"
  if (cd "$OUT/f2" && FINAL_BASE="$BASE" timeout 30 "$OUT/f2_bin") >"$log" 2>&1; then
    record r08f_f2_telemetry PASS "$(tail -n 1 "$log")"
    grep -q "PASS F2 completed prediction recorded once" "$log" || { record r08f_f2_completed FAIL "completed part skipped"; }
  else
    record r08f_f2_telemetry FAIL "exit=$?"; tail -n 25 "$log"
  fi
else
  record r08f_f2_telemetry FAIL "compile"; tail -n 20 "$OUT/f2.cc"
fi

# 4. F1 fallback failure releases guard and later reader retries.
if $CXX_BIN $COMMON $SAN tests/r08f_final/test_f1_release.cpp \
    source/shared/manga_online.cpp tests/audit03/stb.cpp \
    -I"$HOST_CURL/usr/include/x86_64-linux-gnu" -L"$HOST_CURL/lib" -pthread -lcurl \
    -o "$OUT/f1_bin" 2>"$OUT/f1.cc"; then
  log="$OUT/f1.log"
  if (cd "$OUT/f1" && FINAL_BASE="$BASE" FINAL_JPEG="$ROOT/tests/audit10/bands.jpg" \
      FINAL_STATS="$OUT/stats" timeout 60 "$OUT/f1_bin") >"$log" 2>&1; then
    record r08f_f1_fallback_release PASS "$(tail -n 1 "$log")"
  else
    record r08f_f1_fallback_release FAIL "exit=$?"; tail -n 25 "$log"
  fi
else
  record r08f_f1_fallback_release FAIL "compile"; tail -n 20 "$OUT/f1.cc"
fi

echo
echo "=== RESUMEN R08F-FINAL HOST ==="
for r in "${RESULTS[@]}"; do IFS='|' read -r n s note <<<"$r"; printf '%-44s %-8s %s\n' "$n" "$s" "$note"; done
exit $fail
