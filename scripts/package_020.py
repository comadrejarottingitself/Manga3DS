#!/usr/bin/env python3
"""Private FINAL artifacts, exact versioned filenames and SHA256.
Run in a completed build tree; no network, no SD writes, no publishing.
"""
from pathlib import Path
import hashlib, shutil, tarfile, zipfile, sys
root=Path(__file__).resolve().parents[1]
out=Path(sys.argv[1]).resolve();out.mkdir(parents=True,exist_ok=True)
version='0.2.0'
base='Manga3DS-0.2.0'
assert ('#define BUILD_NAME "'+version+'"') in (root/'include/app/version.h').read_text()
assert (root/'Manga3DS.3dsx').open('rb').read(4)==b'3DSX'
assert version.encode() in (root/'Manga3DS.elf').read_bytes()
assert (root/'Manga3DS.cia').stat().st_size>1000000
files={}
for ext in ('cia','3dsx'):
 src=root/f'Manga3DS.{ext}'; name=f'Manga3DS-{version}.{ext}'; dst=out/name; shutil.copyfile(src,dst);files[name]=dst
demo=root/'assets/nocturne_demo/Manga3DS-Nocturne-Demo.cbz'
assert demo.is_file()
files[demo.name]=out/demo.name; shutil.copyfile(demo,files[demo.name])
sha=lambda p: hashlib.file_digest(p.open('rb'),'sha256').hexdigest()
manifest=''.join(f'{sha(p)}  {name}\n' for name,p in files.items())
manifest_path=out/'SHA256SUMS';manifest_path.write_text(manifest)
for name in ['LEEME-0.2.0.txt','instalar-020.sh','recoger-logs-020.sh','0.2.0-AUDITORIA.md','0.2.0-PROTECTED.sha256','R13-PRUEBA.md','README.md']:
 p=root/name; assert p.is_file(),name; files[name]=p
files['SHA256SUMS']=manifest_path
# Full notices, not only summaries, shipped in a clearly dedicated folder.
legal=root/'dist/romfs/3ds/3dslibris/licenses'
assert (legal/'AUTHORS.md').is_file() and (legal/'AGPL-3.0-or-later.txt').is_file()
for p in legal.iterdir():
 if p.is_file():files['Third Party Licenses/'+p.name]=p
for dirpart in ['auditoria-020','docs/nocturne-020']:
 directory=root/dirpart
 if directory.is_dir():
  for p in directory.rglob('*'):
   if p.is_file() and p.suffix.lower() not in ('.ppm','.raw','.rgb','.o','.elf','.bin','.exe'):
    files[p.relative_to(root).as_posix()]=p
pkg=out/(base+'-PRUEBA.zip')
with zipfile.ZipFile(pkg,'w',zipfile.ZIP_DEFLATED,compresslevel=5) as z:
 for name,p in files.items(): z.write(p,name)
with zipfile.ZipFile(pkg) as z:
 assert z.testzip() is None
 for name in (f'Manga3DS-{version}.cia',f'Manga3DS-{version}.3dsx'):
  assert hashlib.sha256(z.read(name)).hexdigest()==sha(out/name)
 assert len([n for n in z.namelist() if n.endswith('.cia')])==1
 assert len([n for n in z.namelist() if n.endswith('.3dsx')])==1
hbl=out/(base+'-HBL.zip')
with zipfile.ZipFile(hbl,'w',zipfile.ZIP_DEFLATED,compresslevel=5) as z:
 z.write(out/f'Manga3DS-{version}.3dsx','3ds/manga3ds/Manga3DS.3dsx')
 z.write(root/'LEEME-0.2.0.txt','LEEME.txt')
 for name,p in files.items():
  if name.startswith('Third Party Licenses/'):z.write(p,name)
with zipfile.ZipFile(hbl) as z:
 assert z.testzip() is None
 assert hashlib.sha256(z.read('3ds/manga3ds/Manga3DS.3dsx')).hexdigest()==sha(out/f'Manga3DS-{version}.3dsx')
release_manifest=out/'SHA256SUMS-RELEASE'
release_manifest.write_text(''.join(f'{sha(p)}  {p.name}\n' for p in (out/f'Manga3DS-{version}.cia',out/f'Manga3DS-{version}.3dsx',hbl)))
archive=out/(base+'-source.tar.gz')
excluded_roots={'build','dist','build-tests','.home-tools','.git','.agents','.codex','.aws','auditoria-rebuild','auditoria-polish','auditoria-identity','auditoria-final','icon-preview','hardware-logs-r08f2','hardware-logs-r08f2b','logs-r08f2-20261224-131920','copia-respaldo-inmanga-2026-12-22'}
excluded_exact={'Manga3DS.elf','Manga3DS.cia','Manga3DS.3dsx','Manga3DS.smdh','manga.su'}
def keep(info):
 parts=Path(info.name).parts[1:]
 if not parts:return info
 if parts[0] in excluded_roots or parts[0] in excluded_exact:return None
 if any(p.startswith('hardware-logs-') for p in parts):return None
 if len(parts)==1 and (parts[0].endswith('.tar.gz') or parts[0].endswith('.zip') or parts[0].endswith('.log')):return None
 if parts[:3] in [('third_party','mupdf','build'),('third_party','djvulibre','build')]:return None
 if any(p=='__pycache__' for p in parts) or info.name.endswith('.pyc'):return None
 if parts[0] in ('docs','auditoria-020') and info.name.endswith(('.ppm','.rgb','.raw','.o','.elf')):return None
 return info
with tarfile.open(archive,'w:gz',compresslevel=5) as t: t.add(root,arcname='0.2.0',filter=keep)
with tarfile.open(archive) as t:
 names=t.getnames(); required=['Makefile','source/manga.cpp','source/settings/app_prefs.cpp','include/app/version.h','include/visual/nocturne_v4_engine.h','compilar-020.sh','pruebas-020.sh','scripts/build_mupdf_minimal.sh','third_party/mupdf/Makelists','third_party/djvulibre/config.h','assets/cia/build-cia.rsf','0.2.0-AUDITORIA.md'];assert all('0.2.0/'+p in names for p in required)
 assert '0.2.0/Manga3DS.cia' not in names
 print('Source members',len(names))
for p in (out/f'Manga3DS-{version}.cia',out/f'Manga3DS-{version}.3dsx',pkg,hbl,archive):print(p.name,p.stat().st_size,sha(p))
