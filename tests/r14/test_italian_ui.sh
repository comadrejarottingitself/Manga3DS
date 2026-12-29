#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
python3 - <<'PY' > "$d/italian-tour-under-test.inc"
from pathlib import Path
import re
s=Path('include/manga_nocturne_dialog.inc').read_text()
pat=r'\bw\(((?:\s*"(?:\\.|[^"\\])*"\s*,){5}\s*"(?:\\.|[^"\\])*"\s*)\)'
it=[re.findall(r'"(?:\\.|[^"\\])*"',m.group(1))[-1] for m in re.finditer(pat,s)]
assert len(it)==77
assert '"Obbligatorio")' in s
print('static const char*itTour[]={'+','.join(it+['"Obbligatorio"','"Facoltativo"'])+'};')
PY
flags=(-std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude -I"$d")
g++ "${flags[@]}" tests/r14/test_italian_ui.cpp source/reader/reader_custom_bindings.cpp -o "$d/it"
ASAN_OPTIONS=detect_leaks=0 "$d/it"
g++ "${flags[@]}" tests/r12/test_release_onboarding.cpp -o "$d/onboard"
ASAN_OPTIONS=detect_leaks=0 "$d/onboard"
g++ "${flags[@]}" tests/r14/test_frpt_ui.cpp -o "$d/prior"
ASAN_OPTIONS=detect_leaks=0 "$d/prior"
