#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
# Verify the actual controller row/action membership and dispatch, rather than
# merely testing a reimplemented list. Original option branches remain intact.
python3 - <<'PY'
import re,pathlib
s=pathlib.Path('include/manga_home.inc').read_text()
rows=re.findall(r'add\(Setting::(\w+),',s)
old=['Rotation','Direction','Immersive','Controls','Quality','Sharp','Engine','Motion','Theme','Model','Provider','ContentLanguage','Language','Update','Diagnostics','SessionReport','Logs','Tutorial','Licenses','Exit']
assert set(rows)==set(old+['ReadingGroup','InterfaceGroup','ContentGroup','SystemGroup']) and len(rows)==len(set(rows))==24
assert all(re.search(r'action==Setting::'+x+r'\b',s) for x in old)
assert 'if(opt.known())add(Setting::Engine' in s
assert 'List opts=onboarding::contentOptions();' in s
assert 'pick("Idioma de lectura",opts,pos' in s
assert 'heads.push_back("Guardados")' in s and 'add(Setting::Saved' not in s
assert 'settingsMenu.Enter(action,p)' in s and 'settingsMenu.Back(p)' in s and 'settingsMenu.Back(cursor[4])' in s
print('PASS actual controller row membership and unchanged action dispatch coverage')
PY
g++ -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude tests/r14/test_settings_groups.cpp -o "$d/test"
ASAN_OPTIONS=detect_leaks=0 "$d/test"
