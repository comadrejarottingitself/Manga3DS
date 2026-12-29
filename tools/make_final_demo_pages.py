#!/usr/bin/env python3
"""Prepare genuine, licensed manga artwork (never synthetic pages).
Input directory: three original Fodongo JPEGs with the verified SHA-256 below.
"""
from PIL import Image,ImageOps
from pathlib import Path
import hashlib,sys,zipfile,struct
root=Path(__file__).resolve().parents[1]; out=root/'assets/nocturne_demo';out.mkdir(exist_ok=True)
src=Path(sys.argv[1]) if len(sys.argv)>1 else out/'original'
expected=['0c0aa476e5ac92b56cd562e6164606082a2f5bc9943bf0328262c0bae39720ca','5eb5429e93d7a8ccaed1d435f2a967641b824c038fc14eeb48de19848ab89130','a59ae739333f6093ba9ce8661d1dc52842df5432061e3d57867a74fe28028695']
for i,digest in enumerate(expected,1):
 p=src/f'About-a-Shipwreck-Haruka-Kanata-p{i:02}.jpg';assert hashlib.sha256(p.read_bytes()).hexdigest()==digest,p
 im=Image.open(p).convert('RGB');assert im.size==(1650,2550); im=im.resize((582,900),Image.Resampling.LANCZOS);im.save(out/f'{i:02}.png',optimize=True)
 with (out/f'{i:02}.rgb565').open('wb') as f:
  pixels=bytearray();
  for r,g,b in im.getdata():pixels.extend(struct.pack('<H',((r>>3)<<11)|((g>>2)<<5)|(b>>3)))
  f.write(pixels)
with zipfile.ZipFile(out/'Manga3DS-Nocturne-Demo.cbz','w',zipfile.ZIP_DEFLATED) as z:
 for i in range(1,4):z.write(out/f'{i:02}.png',f'{i:02}.png')
 z.write(out/'ATTRIBUTION.md','ATTRIBUTION.md')
print('Verified original licensed 3-page source; resized and RGB565 outputs, ordered CBZ.')
