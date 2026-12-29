#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
base=${1:-../R15/source/manga.cpp}
python3 tests/extract_test_function.py source/manga.cpp 'static string registeredAlternateFor(const string&u){' | sed 's/registeredAlternateFor(/registeredImpl(/' > "$d/registered.inc"
python3 tests/extract_test_function.py source/manga.cpp 'static string workIdentityKey(' > "$d/identity.inc"
python3 tests/extract_test_function.py source/manga.cpp 'static string logicalWorkKey(' >> "$d/identity.inc"
python3 tests/extract_test_function.py "$base" 'static vector<string> workKeyCandidates(' | sed 's/workKeyCandidates(/workKeyCandidatesBefore(/' > "$d/before.inc"
python3 tests/extract_test_function.py "$base" 'static int logicalChapterIndex(' | sed 's/logicalChapterIndex(/logicalChapterIndexBefore(/;s/workKeyCandidates(/workKeyCandidatesBefore(/' >> "$d/before.inc"
python3 tests/extract_test_function.py source/manga.cpp 'static vector<string> workKeyCandidates(' > "$d/after.inc"
python3 tests/extract_test_function.py source/manga.cpp 'static int logicalChapterIndex(' >> "$d/after.inc"
basehome="$(dirname "$base")/../include/manga_home.inc"
python3 tests/extract_test_function.py "$base" 'string filename(string parent,string chapter){' | sed 's/filename(/filenameBefore(/' > "$d/names.inc"
python3 tests/extract_test_function.py source/manga.cpp 'static unsigned filenameHash(' >> "$d/names.inc"
python3 tests/extract_test_function.py source/manga.cpp 'string filename(string parent,string chapter){' >> "$d/names.inc"
python3 tests/extract_test_function.py "$basehome" 'int match12(' | sed 's/match12(/match12Before(/;s/filename(/filenameOld(/' > "$d/match.inc"
python3 tests/extract_test_function.py include/manga_home.inc 'int match12(' | sed 's/filename(/filenameNew(/' >> "$d/match.inc"
g++ -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude -I"$d" tests/r14/test_chapter_open_speed.cpp -o "$d/probe"
ASAN_OPTIONS=detect_leaks=0 "$d/probe"
g++ -std=c++11 -O2 -Iinclude -I"$d" tests/r14/test_chapter_open_speed.cpp -o "$d/bench"
"$d/bench"
