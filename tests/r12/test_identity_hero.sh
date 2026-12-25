#!/usr/bin/env bash
# Synthetic source only. Build the actual vendored WebP/AVIF/STB pipeline in
# an isolated temp location, not the shared ARM build or release directory.
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
out=${CODEC_OUT:-$d/obj}
python3 - "$d" <<'PY'
from PIL import Image
import sys
from pathlib import Path
out=Path(sys.argv[1])
im=Image.new("RGB",(288,400));p=im.load()
for y in range(400):
 for x in range(288):
  g=222 if (x//3+y//3)%2 else 25;p[x,y]=(g,(g+x)%256,(g+y)%256)
for fmt in ("PNG","JPEG","WEBP","AVIF"):
 im.save(out/("detail."+fmt.lower()),format=fmt)
PY
make -s -j4 -C third_party/covers OUT="$out" EXTRA="-U__SSE2__ -U__SSE4_1__"
${CXX:-g++} -std=c++11 -O1 -DM3_COVER_CODECS -Iinclude -Ithird_party/stb \
 -Ithird_party/covers/webp -Ithird_party/covers/avif/include \
 tests/r12/test_identity_hero.cpp tests/audit03/stb.cpp "$out/libcovers.a" -o "$d/verify"
"$d/verify" "$d"/detail.*
