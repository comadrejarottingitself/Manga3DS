#!/usr/bin/env python3
"""Replace only the small 24x24 RGB565 icon in a generated SMDH/ICN.
Bannertool creates the CIA metadata/rating flags normally; devkitPro smdhtool
provides the separately sampled small icon. Never mutate titles, ratings,
region flags, or the large icon. Fail closed if large pixels differ.
Usage: patch_smdh_small_icon.py target.smdh large.png small.png [--smdhtool path]
"""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile

SMALL_START=0x2040
LARGE_START=0x24C0
SMDH_SIZE=0x36C0

def png_size(p):
    with p.open('rb') as f: header=f.read(24)
    if len(header)!=24 or header[:8]!=b'\x89PNG\r\n\x1a\n' or header[12:16]!=b'IHDR': raise ValueError(f'not a PNG: {p}')
    return struct.unpack('>II',header[16:24])

def read_smdh(p):
    b=p.read_bytes()
    if len(b)!=SMDH_SIZE or b[:4]!=b'SMDH': raise ValueError(f'not a complete SMDH: {p}')
    return b

def patch(target,large,small,smdhtool):
    if png_size(large)!=(48,48) or png_size(small)!=(24,24): raise ValueError('Expected native 48x48 and 24x24 PNG inputs')
    original=read_smdh(target)
    with tempfile.TemporaryDirectory(prefix='manga-smdh-donor-') as td:
        donor=Path(td)/'donor.smdh'
        subprocess.run([smdhtool,'--create','Manga3DS','Manga3DS','comadreja',str(large.resolve()),str(donor),str(small.resolve())],check=True)
        art=read_smdh(donor)
    if original[LARGE_START:]!=art[LARGE_START:]:
        raise ValueError('Large RGB565 payload does not match; refusing to alter wrong SMDH/icon')
    updated=original[:SMALL_START]+art[SMALL_START:LARGE_START]+original[LARGE_START:]
    assert len(updated)==SMDH_SIZE and updated[:SMALL_START]==original[:SMALL_START] and updated[LARGE_START:]==original[LARGE_START:]
    if updated!=original:
        # Atomic replacement in the same directory; no partial SMDH on error.
        temp=None
        try:
            with tempfile.NamedTemporaryFile(dir=target.parent,prefix='.'+target.name+'.',delete=False) as f:
                temp=Path(f.name);f.write(updated);f.flush();os.fsync(f.fileno())
            os.chmod(temp,target.stat().st_mode & 0o777)
            if target.read_bytes()!=original: raise ValueError('SMDH changed concurrently')
            os.replace(temp,target);temp=None
        finally:
            if temp is not None:temp.unlink(missing_ok=True)
    assert target.read_bytes()==updated
    print(f'{target}: native 24x24 icon installed; metadata and 48x48 unchanged')

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('target',type=Path);parser.add_argument('large',type=Path);parser.add_argument('small',type=Path)
    parser.add_argument('--smdhtool',default='smdhtool')
    args=parser.parse_args();patch(args.target,args.large,args.small,args.smdhtool)
