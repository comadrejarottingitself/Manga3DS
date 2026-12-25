#!/usr/bin/env python3
"""Regenerate the two production SMDH PNGs from the exact 24px approved asset.
Requires Pillow only for optional asset recreation, not for the build.
"""
from pathlib import Path
import hashlib
from PIL import Image
root=Path(__file__).resolve().parents[1]
src=root/'assets/nocturne_original/manga3ds_icono_24_user_approved.png'
assert hashlib.sha256(src.read_bytes()).hexdigest()=='17f4252a8ac768ef20c4f67b01869f1ce8c083efda36f53e535e62edd9100ef2'
original=Image.open(src).convert('RGBA')
assert original.size==(24,24)
assert set(original.getchannel('A').getdata())=={0,255}
small=Image.new('RGB',(24,24),'#090809')
small.paste(original,(0,0),original)
small.save(root/'assets/release/manga-reading-icon-24.png')
small.resize((48,48),Image.Resampling.NEAREST).save(root/'assets/release/manga-reading-icon.png')
assert all(small.getpixel((x,y))==original.getpixel((x,y))[:3] for y in range(24) for x in range(24) if original.getpixel((x,y))[3]==255)
print('Approved 24px original retained; 48px exact 2x nearest, only transparent pixels filled')
