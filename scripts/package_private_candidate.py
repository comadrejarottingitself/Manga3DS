#!/usr/bin/env python3
import argparse,hashlib,zipfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--stage',type=Path,required=True);p.add_argument('--version',required=True);p.add_argument('--status',type=Path,required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--guide',type=Path);a=p.parse_args()
files=[a.stage/f'Manga3DS-{a.version}.cia',a.stage/f'Manga3DS-{a.version}-HBL.zip']
qr_files=[a.stage/'UNIVERSAL-QR-URL.txt',a.stage/'QR-UNIVERSAL-TRAS-PUBLICAR.png']
assert all(x.is_file() for x in qr_files)
expected={name:digest for digest,name in (line.split(None,1) for line in (a.stage/'SHA256SUMS').read_text().splitlines())}
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
assert all(expected[x.name]==sha(x) for x in files)
with zipfile.ZipFile(a.output,'w',zipfile.ZIP_DEFLATED) as z:
 for x in files+qr_files:z.write(x,x.name)
 z.writestr('SHA256SUMS',''.join(f'{sha(x)}  {x.name}\n' for x in files+qr_files));z.write(a.status,'STATUS.txt')
 if a.guide:z.write(a.guide,'LEEME.txt')
with zipfile.ZipFile(a.output) as z:assert z.testzip() is None
print(a.output,a.output.stat().st_size,sha(a.output))
