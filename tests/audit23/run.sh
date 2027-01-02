#!/usr/bin/env bash
# AUDIT23 real-behavior host suite against a local HTTPS fixture server.
# This is a PC/glibc simulation of the ARM code paths, not a console run.
set -euo pipefail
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

mkdir -p "$OUT/certs"
openssl req -x509 -newkey rsa:2048 -nodes -days 2 \
  -keyout "$OUT/certs/key.pem" -out "$OUT/certs/cert.pem" \
  -subj "/CN=127.0.0.1" \
  -addext "subjectAltName=IP:127.0.0.1" >/dev/null 2>&1

: > "$OUT/stats"
python3 "$ROOT/tests/audit23/server.py" \
  "$OUT/certs/cert.pem" "$OUT/certs/key.pem" "$OUT/stats" "$OUT/port" \
  "$ROOT/tests/audit10/bands.jpg" &
SERVER_PID=$!
for _ in $(seq 1 200); do
  [ -s "$OUT/port" ] && break
  sleep 0.02
done
[ -s "$OUT/port" ] || { echo "server did not start" >&2; exit 1; }
BASE="https://127.0.0.1:$(cat "$OUT/port")"
JPEG="$ROOT/tests/audit10/bands.jpg"

# shellcheck disable=SC2086
"$CXX_BIN" -D__3DS__ -DMANGA_NETWORK_BUFFER_TEST -std=c++17 -O1 -g -ffunction-sections -fdata-sections \
  -Wl,--gc-sections -Wno-deprecated-declarations \
  ${AUDIT23_EXTRA_FLAGS:-} \
  -Itests/audit23 -Iinclude -Ithird_party/minizip/include -Ithird_party/stb \
  tests/audit23/flow.cpp source/shared/manga_online.cpp tests/audit03/stb.cpp source/stats/reading_stats.cpp \
  -I"$HOST_CURL/usr/include/x86_64-linux-gnu" -L"$HOST_CURL/lib" \
  -pthread -lcurl -o "$OUT/flow"

# shellcheck disable=SC2086
"$CXX_BIN" -D__3DS__ -DMANGA_NETWORK_BUFFER_TEST -std=c++17 -O1 -g -ffunction-sections -fdata-sections \
  -Wl,--gc-sections -Wno-deprecated-declarations \
  ${AUDIT23_EXTRA_FLAGS:-} \
  -Itests/audit23 -Iinclude -Isource -Ithird_party/minizip/include -Ithird_party/stb \
  tests/audit23/worker.cpp source/shared/manga_online.cpp tests/audit03/stb.cpp source/formats/common/pdf_view_utils.cpp \
  -I"$HOST_CURL/usr/include/x86_64-linux-gnu" -L"$HOST_CURL/lib" \
  -pthread -lcurl -o "$OUT/worker"

run_scenario() {
  local name="$1" dir="$2"
  mkdir -p "$dir/sdmc:/3ds/manga3ds/cache" "$dir/sdmc:/3ds/manga3ds/book" \
           "$dir/romfs:"
  cp "${AUDIT23_CA_FILE:-$OUT/certs/cert.pem}" "$dir/romfs:/ca.pem"
  : > "$OUT/stats"
  echo "=== AUDIT23 scenario: $name ==="
  (
    cd "$dir"
    AUDIT23_BASE="$BASE" AUDIT23_JPEG="$JPEG" AUDIT23_STATS="$OUT/stats" \
      timeout 90 "$OUT/flow" "$name"
  )
}

if [ "${AUDIT23_ONLY:-}" = "worker_release" ]; then
  mkdir -p "$OUT/worker_only/sdmc:/3ds/manga3ds/cache" "$OUT/worker_only/romfs:"
  cp "$OUT/certs/cert.pem" "$OUT/worker_only/romfs:/ca.pem"
  (cd "$OUT/worker_only" && AUDIT23_BASE="$BASE" AUDIT23_STATS="$OUT/stats" timeout 60 "$OUT/worker")
  exit 0
fi
if [ -n "${AUDIT23_ONLY:-}" ]; then
  run_scenario "$AUDIT23_ONLY" "$OUT/$AUDIT23_ONLY"
  echo "PASS audit23 host suite: $AUDIT23_ONLY"
  exit 0
fi
for name in repeat06 repair21 restart21 menu_fast menu_idle menu_limits deadline stall20 three_changed partialindex-trickle abandoned retryonce disk_index; do
  run_scenario "$name" "$OUT/$name"
done
run_scenario page_index_strict_guard "$OUT/page_index_strict_guard"
run_scenario page_index_directory_compat "$OUT/page_index_directory_compat"
run_scenario online_index_heap_guard "$OUT/online_index_heap_guard"
run_scenario online_prepare_heap_guard "$OUT/online_prepare_heap_guard"
run_scenario online_page_identity "$OUT/online_page_identity"
run_scenario owned_page_index "$OUT/owned_page_index"
run_scenario prediction_seed_heap "$OUT/prediction_seed_heap"
run_scenario saved_reused_index "$OUT/saved_reused_index"
run_scenario prediction_finished "$OUT/prediction_finished"
run_scenario prediction_inflight "$OUT/prediction_inflight"
run_scenario encoded_inflight "$OUT/encoded_inflight"
run_scenario index_inflight "$OUT/index_inflight"
run_scenario cancel_index_wait "$OUT/cancel_index_wait"
run_scenario late_timeout "$OUT/late_timeout"
run_scenario errors_malformed "$OUT/errors_malformed"
run_scenario slow_interrupt_cancel "$OUT/slow_interrupt_cancel"
run_scenario main_reader_cancel "$OUT/main_reader_cancel"
run_scenario old_cache_limit "$OUT/old_cache_limit"
run_scenario low_heap_receive "$OUT/low_heap_receive"
run_scenario encoded_cache_view "$OUT/encoded_cache_view"
run_scenario rapid_pages_selection "$OUT/rapid_pages_selection"
run_scenario chapters_local "$OUT/chapters_local"
run_scenario neighbor_apt_exit "$OUT/neighbor_apt_exit"
run_scenario online_transition_rollback "$OUT/online_transition_rollback"
run_scenario splash_apt_exit "$OUT/splash_apt_exit"
run_scenario queue_recovery "$OUT/queue_recovery"
run_scenario queue_apt_exit "$OUT/queue_apt_exit"
run_scenario download_ui_apt_exit "$OUT/download_ui_apt_exit"
run_scenario menu_apt_exit "$OUT/menu_apt_exit"
run_scenario source_report_privacy "$OUT/source_report_privacy"
run_scenario progress_read_guard "$OUT/progress_read_guard"
run_scenario progress_retry_guard "$OUT/progress_retry_guard"
run_scenario presented_progress "$OUT/presented_progress"
run_scenario displayed_chapter_identity "$OUT/displayed_chapter_identity"
run_scenario shutdown_displayed_progress "$OUT/shutdown_displayed_progress"
run_scenario page_marker_guard "$OUT/page_marker_guard"
run_scenario resume_marker_guard "$OUT/resume_marker_guard"
run_scenario ref_marker_guard "$OUT/ref_marker_guard"
run_scenario download_identity_repair "$OUT/download_identity_repair"
run_scenario legacy_list_guard "$OUT/legacy_list_guard"
run_scenario startup_ref_read_budget "$OUT/startup_ref_read_budget"
run_scenario chapter_catalog_cache_guard "$OUT/chapter_catalog_cache_guard"
run_scenario shared_stamp_recovery "$OUT/shared_stamp_recovery"
run_scenario progress_conflict_write "$OUT/progress_conflict_write"
run_scenario progress_chapter_tie "$OUT/progress_chapter_tie"
run_scenario library_read_guard "$OUT/library_read_guard"
run_scenario alternate_read_guard "$OUT/alternate_read_guard"
run_scenario alternate_batch "$OUT/alternate_batch"
run_scenario memory_covers "$OUT/memory_covers"
run_scenario remanga "$OUT/remanga"
run_scenario mangalib "$OUT/mangalib"
run_scenario recovery_ru "$OUT/recovery_ru"
run_scenario r08e1_switch "$OUT/r08e1_switch"
run_scenario search_transport_empty "$OUT/search_transport_empty"

mkdir -p "$OUT/reopen/sdmc:/3ds/manga3ds/cache" \
         "$OUT/reopen/sdmc:/3ds/manga3ds/book" "$OUT/reopen/romfs:"
cp "$OUT/certs/cert.pem" "$OUT/reopen/romfs:/ca.pem"
: > "$OUT/stats"
echo "=== AUDIT23 scenario: reopen_write ==="
(cd "$OUT/reopen" && AUDIT23_BASE="$BASE" AUDIT23_JPEG="$JPEG" \
  AUDIT23_STATS="$OUT/stats" timeout 90 "$OUT/flow" reopen_write)
echo "=== AUDIT23 scenario: reopen_read (fresh process, same SD data) ==="
(cd "$OUT/reopen" && AUDIT23_BASE="$BASE" AUDIT23_JPEG="$JPEG" \
  AUDIT23_STATS="$OUT/stats" timeout 90 "$OUT/flow" reopen_read)

echo "=== AUDIT23 scenario: worker_release ==="
(
  cd "$OUT/reopen"
  AUDIT23_BASE="$BASE" AUDIT23_STATS="$OUT/stats" \
    timeout 60 "$OUT/worker"
)

echo "PASS audit23 host suite: all scenarios"
