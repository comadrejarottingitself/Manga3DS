#!/usr/bin/env python3
"""Prepare private stable release assets; never publishes."""
import argparse,hashlib,struct,shutil,tempfile,os,re,sys,zipfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from check_cia import verify
LATEST_CIA_URL='https://github.com/comadrejarottingitself/Manga3DS/releases/latest/download/Manga3DS.cia'
def check(cia,dsx,version,rev):
 c=cia.read_bytes();d=dsx.read_bytes();verify(c,rev);a=lambda n:(n+63)&~63
 hdr,_,_,cert,ticket,tmd,meta,size=struct.unpack_from('<IHHIIIIQ',c);start=a(a(a(hdr)+cert)+ticket);sig=struct.unpack_from('>I',c,start)[0];base=start+{0x10004:0x140,0x10003:0x240,0x10005:0x80}[sig];revision,count=struct.unpack_from('>HH',c,base+0x9c);body=a(start+tmd);_,index,_,body_size=struct.unpack_from('>IHHQ',c,base+0x9c4)
 if revision!=rev or count!=1 or index!=0 or body_size!=size or body+size>len(c) or c[body+0x100:body+0x104]!=b'NCCH':raise ValueError('CIA content')
 if hashlib.sha256(c[body:body+size]).digest()!=c[base+0x9c4+16:base+0x9c4+48]:raise ValueError('CIA TMD hash')
 if d[:4]!=b'3DSX':raise ValueError('3DSX header')
 off,length=struct.unpack_from('<II',d,0x20);m=a(body+size);icon=c[m+0x400:m+0x400+0x36c0];other=d[off:off+length]
 if meta!=0x3ac0 or length!=0x36c0 or len(icon)!=length or icon[:4]!=b'SMDH' or other[:4]!=b'SMDH' or icon[0x2040:]!=other[0x2040:]:raise ValueError('SMDH mismatch')
 for b in (icon,other):
  if ('Manga3DS '+version).encode('utf-16le') not in b:raise ValueError('SMDH version')
def build_hbl(src,out):
 root=Path(__file__).resolve().parents[1]
 with zipfile.ZipFile(out,'w',zipfile.ZIP_DEFLATED) as z:
  z.write(src,'3ds/manga3ds/Manga3DS.3dsx')
  for p in (root/'LICENSE',root/'AUTHORS.md',root/'THIRD_PARTY_NOTICES.md',*sorted((root/'LICENSES').glob('*'))):
   if p.is_file():z.write(p,str(p.relative_to(root)))
  z.writestr('INSTALL.txt','Extract the 3ds folder at the root of your microSD. Open Manga3DS in Homebrew Launcher.\n')
 with zipfile.ZipFile(out) as z:
  if z.testzip() is not None or z.read('3ds/manga3ds/Manga3DS.3dsx')!=src.read_bytes():raise ValueError('HBL archive verification failed')
def stage(version,rev,cia,dsx,out):
 if not re.fullmatch(r'\d+\.\d+\.\d+',version) or out.exists():raise ValueError('Invalid version/stage')
 if any(not p.is_file() or p.stat().st_size>64*1024*1024 for p in (cia,dsx)):raise ValueError('Invalid binary')
 check(cia,dsx,version,rev);out.parent.mkdir(parents=True,exist_ok=True)
 with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
  t=Path(tmp)/'stage';t.mkdir();a=t/f'Manga3DS-{version}.cia';b=t/'Manga3DS.cia';x=t/f'Manga3DS-{version}.3dsx';shutil.copyfile(cia,a);shutil.copyfile(a,b);shutil.copyfile(dsx,x)
  assert a.read_bytes()==b.read_bytes();hbl=t/f'Manga3DS-{version}-HBL.zip';build_hbl(x,hbl);(t/'SHA256SUMS').write_text(''.join(f'{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n' for p in (a,b,x,hbl)));(t/'UNIVERSAL-QR-URL.txt').write_text(LATEST_CIA_URL+'\n')
  # This static QR was independently decoded to LATEST_CIA_URL. Pin its bytes
  # so a changed design cannot accidentally ship a version-specific link.
  qr=Path(__file__).resolve().parents[1]/'docs'/'QR-universal-030.png'
  if hashlib.sha256(qr.read_bytes()).hexdigest()!='7d416cb18ba361c8455ed2cd4c55f4e74081d858e317d5f27b6db00189edca9c':raise ValueError('Universal QR changed; decode and verify it before staging')
  shutil.copyfile(qr,t/'QR-UNIVERSAL-TRAS-PUBLICAR.png')
  os.rename(t,out)
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--version',required=True);p.add_argument('--revision',type=int,required=True);p.add_argument('--cia',type=Path,required=True);p.add_argument('--3dsx',type=Path,dest='dsx',required=True);p.add_argument('--output',type=Path,required=True);a=p.parse_args();stage(a.version,a.revision,a.cia,a.dsx,a.output)
