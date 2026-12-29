#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
python3 tests/extract_test_function.py source/manga.cpp 'static string registeredAlternateFor(const string&u){' > "$d/lookup.inc"
python3 tests/extract_test_function.py include/manga_home.inc 'bool isReliablePair(' >> "$d/lookup.inc"
python3 tests/extract_test_function.py include/manga_home.inc 'string reliableAlternateFor(' >> "$d/lookup.inc"
python3 tests/extract_test_function.py include/manga_nocturne_menu.inc 'struct PaintAlternateMemo{' > "$d/memo.inc"
echo ';' >> "$d/memo.inc"
python3 - <<'PY'
from pathlib import Path
home=Path('include/manga_home.inc').read_text()
ui=Path('include/manga_ui.inc').read_text()
menu=Path('include/manga_nocturne_menu.inc').read_text()
m=home[home.index('  PaintAlternateMemo paintAlt;'):]
assert m.index('while(!stop&&aptMainLoop())')<m.index('if(ch||fin)')<m.index('paintAlt.Clear()')<m.index('suni::SyncGridView')<m.index('info(tab==4')
assert 'info(tab==4?nvLastHero:item=="Buscar manga"?"":item,desc,hint,action,"",-1,&paintAlt)' in m
assert 'if(changed){\n    if(tab==0)rowsDirty=true;\n    dirty=true;refresh=true;break;' in m
c=ui[ui.index('int chapterView('):]
assert 'altSource=reliableAlternateFor(parent)' in c
assert 'paintAlt.Remember(parent,altSource)' in c
assert c.count('refreshAlternate();')==3
assert 'if((k&KEY_SELECT)&&!reliableAlternateFor(parent).empty())' in c
assert 'if(y>=33&&y<64&&!reliableAlternateFor(parent).empty())' in c
assert 'paintAlt?paintAlt->Find(u):reliableAlternateFor(u)' in menu
assert 'alternate=reliableAlternateFor(u)' in home
print('PASS scope/search/queue invalidation and live action routing')
PY
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude -I"$d" tests/r14/test_paint_alternate.cpp -o "$d/probe"
ASAN_OPTIONS=detect_leaks=0 "$d/probe"
g++ -std=c++17 -O2 -Iinclude -I"$d" tests/r14/test_paint_alternate.cpp -o "$d/bench"
"$d/bench"
