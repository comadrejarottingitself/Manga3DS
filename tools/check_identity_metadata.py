#!/usr/bin/env python3
"""Check actual final 3DSX and CIA bytes, not just Makefile metadata."""
from pathlib import Path
import hashlib, struct
root=Path(__file__).resolve().parents[1]
version='Manga3DS 0.2.0-R12-NOCTURNE-IDENTITY'
romfs=root/'dist/romfs/3ds/3dslibris/licenses'
expected={'AUTHORS.md','THIRD_PARTY_NOTICES.md','LICENSE.txt','AGPL-3.0-or-later.txt','GPL-2.0-or-later.txt','Ani3DS-GPL-3.txt','MANGA-CLI.txt','PDF_SOURCE_RELEASE.md','MuPDF-COPYING.txt','DjVuLibre-COPYING.txt','DjVuLibre-COPYRIGHT.txt','WebP-COPYING.txt','AVIF-LICENSE.txt','libyuv-LICENSE.txt','AOM-LICENSE.txt','Liberation-Fonts.txt','DejaVu-Fonts.txt','barlow-condensed-OFL.txt','dm-sans-OFL.txt','OFL-1.1.txt','Apache-2.0.txt'}
assert set(p.name for p in romfs.iterdir() if p.is_file())>=expected
for name,source in [('AUTHORS.md','AUTHORS.md'),('THIRD_PARTY_NOTICES.md','THIRD_PARTY_NOTICES.md'),('LICENSE.txt','LICENSE'),('AGPL-3.0-or-later.txt','LICENSES/AGPL-3.0-or-later.txt'),('GPL-2.0-or-later.txt','LICENSES/GPL-2.0-or-later.txt')]:assert (romfs/name).read_bytes()==(root/source).read_bytes()
assert (root/'docs/third-party/original-3dslibris/QuickStart.txt').is_file()

def check_smdh(p):
 d=p.read_bytes();assert d[:4]==b'SMDH' and len(d)==0x36c0
 count=0
 for i in range(16):
  off=8+i*0x200
  fields=[d[off:off+0x80],d[off+0x80:off+0x180],d[off+0x180:off+0x200]]
  fields=[x.decode('utf-16le',errors='strict').split('\0')[0] for x in fields]
  if any(fields):
   assert fields==['Manga3DS',version,'comadreja'],(i,fields);count+=1
 assert count>0
 print(p.name,count,'populated locales: title Manga3DS, publisher comadreja, exact Identity version')
 return d
hbl=check_smdh(root/'Manga3DS.smdh');cia=check_smdh(root/'build/cia/icon.icn')
assert hbl[0x2040:]==cia[0x2040:], 'CIA/HBL icons differ'
print('48×48 and direct 24×24 RGB565 icon bytes identical between CIA/HBL')
for artifact,icon in [('Manga3DS.3dsx',hbl),('Manga3DS.cia',cia)]:
 data=(root/artifact).read_bytes();assert data.find(icon)>=0, 'exact SMDH absent from '+artifact
 if artifact.endswith('.3dsx'):assert data[:4]==b'3DSX'
 for name in sorted(expected):
  assert data.find(name.encode('utf-16le'))>=0,(artifact,name,'filename')
  assert data.find((romfs/name).read_bytes())>=0,(artifact,name,'contents')
 print(artifact, 'exact SMDH and all',len(expected),'full legal documents + ROMFS names embedded')
print('PASS: visible HOME metadata, icon equivalence, full legal notices in actual binary artifacts')
