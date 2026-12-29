#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d); trap 'rm -rf "$d"' EXIT
base=${1:-.}
extract() { python3 tests/extract_test_function.py "$1" "$2"; }
for f in 'static void memoPut04(' 'List load(' 'static bool fileMatchesText('; do
  # fileMatchesText is new; baseline also uses exact production code below.
  if [[ "$f" == *fileMatchesText* && "$base" != "." ]]; then continue; fi
  extract "$base/source/manga.cpp" "$f"
done > "$d/load.inc"
for f in 'string idof(' 'string owner(' 'void remember('; do
  extract "$base/include/manga_ui.inc" "$f"
done > "$d/ref.inc"
for f in 'static void chomp05(' 'static string pageIndexName05(' 'static bool pageIndexFresh05(' 'static bool indexName06(' 'static bool trimPageIndex05Pure(' 'static bool samePageIndexOnDisk05(const string &parent' 'static bool savePageIndex05Pure05(const string &parent' 'static bool loadPageIndex05(const string &parent,const string &chapter,List &urls,int expected){'; do
  extract "$base/source/manga.cpp" "$f"
done > "$d/index.inc"
extract "$base/source/manga.cpp" 'static void initUnifiedLibrary(){' > "$d/boot.inc"
python3 - "$base/source/manga.cpp" > "$d/open.inc" <<'PY'
import sys
s=open(sys.argv[1]).read()
a=s.index('   const string idxKey=parent+')
b=s.index('   file=onlineName;',a)
print(s[a:b])
PY
flags=(-std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude -I"$d" -pthread)
if [[ "$base" != "." ]]; then flags+=(-DBASELINE); fi
g++ "${flags[@]}" tests/r14/test_loading_perf.cpp -o "$d/probe"
(cd "$d"; ASAN_OPTIONS=detect_leaks=0 ./probe)
