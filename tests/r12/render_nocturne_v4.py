#!/usr/bin/env python3
"""Native render harness, uses the exact candidate draw source, not HTML.
Synthetic fixture only for compare reproducing the user-supplied reference."""
from pathlib import Path
import sys,subprocess,os,tempfile
from PIL import Image
root=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]).resolve();out.mkdir(parents=True,exist_ok=True)
cover=Path(sys.argv[2]).resolve()
with tempfile.TemporaryDirectory() as d:
 d=Path(d);rgb=d/'cover.rgb'
 rgb.write_bytes(Image.open(cover).convert('RGB').resize((92,130),Image.Resampling.LANCZOS).tobytes())
 args=[os.environ.get('CXX','g++'),'-std=c++11','-I'+str(root/'include'),'-I'+str(root/'tests'),str(root/'tests/r12/render_nocturne_v4.cpp'),'-o',str(d/'render')]
 mode=sys.argv[3] if len(sys.argv)>3 else 'sanitize'
 if mode=='sanitize':args+=['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer']
 else:args+=['-O2','-DCOUNT_UI_ALLOCS']
 subprocess.run(args,check=True)
 env=dict(os.environ);env.setdefault('ASAN_OPTIONS','detect_leaks=0')
 subprocess.run([str(d/'render'),str(out),str(rgb)],check=True,env=env)
