#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
D=$(mktemp -d);trap 'rm -rf -- "$D"' EXIT
cp assets/nocturne_final/mascot/MascotMaster.png "$D/"
cp assets/nocturne_final/mascot/poses/{Welcome,Talk,Think,Smile,Carry,Celebrate}.png "$D/"
python3 tools/generate_mascot_tour_final.py "$D"
cmp "$D/nocturne_polish_art.h" include/visual/nocturne_polish_art.h
python3 - "$D" <<'PY'
from pathlib import Path
from PIL import Image
import numpy as np,sys
for p in Path(sys.argv[1]).glob('*-[0-9]*.png'):
 a=(np.asarray(Image.open(p).convert('RGBA'),dtype=np.uint16)+8)//17;np.minimum(a,15,out=a);r,g,b,l=np.moveaxis(a,-1,0);v=l<<12|r<<8|g<<4|b;v[l==0]=0;v.astype('<u2').tofile(p.with_suffix('.raw'))
PY
g++ -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude tests/r14/test_nocturne_final_mascot.cpp -o "$D/test"
ASAN_OPTIONS=detect_leaks=0 "$D/test" "$D"
