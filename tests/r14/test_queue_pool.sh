#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
base=${1:-.}
extract(){ python3 tests/extract_test_function.py "$1" "$2"; }
for f in 'struct DownloadResult{' 'struct DownloadProgressInfo{';do extract "$base/source/manga.cpp" "$f";echo ';';done > "$d/types.inc"
for f in 'static uint64_t dlNowMs(' 'static uint64_t dlHeapUsedKiB(' 'static fast_cbz::Writer &sharedDownloadWriter(' 'static void releaseDownloadWriterBuffer(' 'static bool publishCompletedCbz(' 'struct PageLogCtx{' 'static void logDownloadPageEvent(' 'static void logDownloadCountDiag(' 'static void logDownloadFailure(' 'static bool verifyCompletedCbz(' 'static DownloadResult downloadChapterPipeline(' 'static inline DownloadResult downloadImpl(Network&net'; do
 extract "$base/source/manga.cpp" "$f"
 if [[ "$f" == 'struct PageLogCtx{' ]]; then echo ';'; fi
done > "$d/production.inc"
flags=(-std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude -I"$d" -pthread)
if [[ "$base" != "." ]];then flags+=(-DBASELINE);fi
g++ "${flags[@]}" tests/r14/test_queue_pool.cpp -lcurl -o "$d/probe"
python3 tests/r14/test_queue_pool.py "$d/probe" "${2:-0}"
