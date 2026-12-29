#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
# Reuse actual production directory helper and ensure main calls it first.
python3 tests/extract_test_function.py source/main.cpp 'static void InitializeSdDirectories(' > "$d/bootdirs-under-test.inc"
python3 - <<'PY'
from pathlib import Path
s=Path('source/main.cpp').read_text(); s=s[s.index('int main('):]
assert s.index('InitializeSdDirectories();')<s.index('MangaBoot(is_new_3ds);')
for p in Path('assets/cia').glob('build-cia*.rsf'):
 lines=dict(line.split(':',1) for line in p.read_text().splitlines() if ':' in line and (line.strip().startswith('SystemMode ') or line.strip().startswith('SystemModeExt ')))
 assert any(k.strip()=='SystemMode' and v.strip().split()[0]=='64MB' for k,v in lines.items()), p
 assert any(k.strip()=='SystemModeExt' and v.strip().split()[0]=='124MB' for k,v in lines.items()), p
print('PASS: retail Old memory mode and unchanged New mode for all CIA descriptors; startup order')
PY
g++ -std=c++11 -O2 -Wall -Wextra -Iinclude -I"$d" tests/r14/test_bootdirs.cpp -o "$d/dirs"
for mode in fresh config legacy; do
 mkdir -p "$d/$mode/sdmc:"
 (cd "$d/$mode"; "$d/dirs" "$mode")
done
g++ -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude tests/r14/test_boot_buffers.cpp -o "$d/buffers"
ASAN_OPTIONS=detect_leaks=0 "$d/buffers"
