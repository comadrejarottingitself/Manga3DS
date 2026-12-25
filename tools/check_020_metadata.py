#!/usr/bin/env python3
"""Check actual final 3DSX and CIA bytes, not just Makefile metadata."""
from pathlib import Path
import hashlib, struct
root=Path(__file__).resolve().parents[1]
version='Manga3DS 0.2.0'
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
 print(p.name,count,'populated locales: title Manga3DS, publisher comadreja, exact FINAL version')
 return d
hbl=check_smdh(root/'Manga3DS.smdh');cia=check_smdh(root/'build/cia/icon.icn')
assert hbl[0x2040:]==cia[0x2040:], 'CIA/HBL icons differ'
print('48×48 and direct 24×24 RGB565 icon bytes identical between CIA/HBL')
# Deterministic reference is generated from the approved original PNG and
# the SDK smdhtool, independent of installed/previous icon data.
import subprocess, tempfile
sdk=root.parent/'sdk-root/opt/devkitpro/tools/bin/smdhtool'
import shutil
tool=shutil.which('smdhtool') or str(sdk)
with tempfile.TemporaryDirectory() as tmp:
 donor=Path(tmp)/'reference.smdh'
 subprocess.run([tool,'--create','Manga3DS','Manga3DS 0.2.0','comadreja',str(root/'assets/release/manga-reading-icon.png'),str(donor),str(root/'assets/release/manga-reading-icon-24.png')],check=True)
 assert donor.read_bytes()[0x2040:]==hbl[0x2040:]
print('PASS exact approved 24px/48px reference art in both binary SMDH payloads')

for artifact,icon in [('Manga3DS.3dsx',hbl),('Manga3DS.cia',cia)]:
 data=(root/artifact).read_bytes();assert data.find(icon)>=0, 'exact SMDH absent from '+artifact
 if artifact.endswith('.3dsx'):assert data[:4]==b'3DSX'
 for name in sorted(expected):
  assert data.find(name.encode('utf-16le'))>=0,(artifact,name,'filename')
  assert data.find((romfs/name).read_bytes())>=0,(artifact,name,'contents')
 print(artifact, 'exact SMDH and all',len(expected),'full legal documents + ROMFS names embedded')
print('PASS: visible HOME metadata, icon equivalence, full legal notices in actual binary artifacts')

# Validate the actual CIA TMD revision, content record, and BOTH icon copies.
d=(root/'Manga3DS.cia').read_bytes()
align=lambda n:(n+63)&~63
header,kind,ver,cert,ticket,tmd,meta,size=struct.unpack_from('<IHHIIIIQ',d)
start=align(align(align(header)+cert)+ticket)
sig=struct.unpack_from('>I',d,start)[0]
base=start+{0x10004:0x140,0x10003:0x240,0x10005:0x80}[sig]
version,content_count=struct.unpack_from('>HH',d,base+0x9c)
assert version==34 and content_count==1
assert d[base+76:base+84].hex().upper()=='000400000F4A7300'
content_id,index,flags,content_bytes=struct.unpack_from('>IHHQ',d,base+0x9c4)
body=align(start+tmd)
assert content_bytes==size and index==0
assert hashlib.sha256(d[body:body+size]).digest()==d[base+0x9c4+16:base+0x9c4+48]
assert d[body+0x100:body+0x104]==b'NCCH'
ex_off,ex_size=struct.unpack_from('<II',d,body+0x1a0)
ex=body+ex_off*0x200
icons=[]
for i in range(10):
 name,offset,length=struct.unpack_from('<8sII',d,ex+16*i)
 if name.rstrip(b"\0")==b'icon':
  icons.append(d[ex+0x200+offset:ex+0x200+offset+length])
assert icons==[cia], 'ExeFS icon not identical'
meta_off=align(body+size)
assert meta==0x3ac0 and d[meta_off+0x400:meta_off+0x400+0x36c0]==cia,'CIA metadata icon differs'
print(f'PASS CIA internal revision {version} (old 33), content ID {content_id:08x}, exact TMD hash, ExeFS icon AND CIA metadata icon, unchanged Title ID')
