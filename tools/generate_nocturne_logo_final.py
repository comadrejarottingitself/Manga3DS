#!/usr/bin/env python3
"""Rebuild only LogoSplash/LogoCompact RGBA4444 tables from approved V20 master."""
from pathlib import Path
from PIL import Image
from itertools import groupby
import re,sys,hashlib
root=Path(__file__).resolve().parents[1]
asset=root/'assets/nocturne_final/LogoMaster.png'
expected='f827883b41de895e4e140c3cc5899a3b3ab92f79ba826b574f50112e94c0ca8c'
if hashlib.sha256(asset.read_bytes()).hexdigest()!=expected: raise SystemExit('Wrong approved master')
header=Path(sys.argv[1]) if len(sys.argv)>1 else root/'include/visual/nocturne_original_art.h'
out=Path(sys.argv[2]) if len(sys.argv)>2 else header
old=header.read_text();new=old
im=Image.open(asset).convert('RGBA');im=im.crop(im.getbbox())
for name,w,h in [('LogoSplash',296,105),('LogoCompact',108,38)]:
 p=im.copy();p.thumbnail((w,h),Image.Resampling.LANCZOS);canvas=Image.new('RGBA',(w,h));canvas.alpha_composite(p,((w-p.width)//2,(h-p.height)//2));canvas.save(asset.parent/(name+'.png'))
 def pack(px):
  r,g,b,a=(min(15,(v+8)//17) for v in px)
  return (a<<12)|(r<<8)|(g<<4)|b if a else 0
 packed=[pack(px) for px in canvas.getdata()];runs=[]
 for pix,it in groupby(packed):
  n=sum(1 for _ in it)
  while n:
   k=min(n,65535);runs.append((k,pix));n-=k
 assert sum(n for n,v in runs)==w*h
 oldre=rf'static const Run k{name}\[\] = \{{.*?\n\}};'
 body='static const Run k'+name+'[] = {\n'+'\n'.join('  '+', '.join('{%d,0x%04x}'%r for r in runs[i:i+8])+',' for i in range(0,len(runs),8))+'\n};'
 oldmatch=re.search(oldre,new,re.S);assert oldmatch
 oldruns=re.findall(r'\{(\d+),0x([0-9a-fA-F]+)\}',oldmatch.group());print(name,'runs',len(oldruns),'->',len(runs),'nontransparent pixels',sum(n for n,v in runs if v>>12),'vs',sum(int(n) for n,v in oldruns if int(v,16)>>12))
 new,count=re.subn(oldre,lambda _:body,new,flags=re.S);assert count==1
# Strict scope: only those two tables differ. Keep kIcon24, mascot art, and renderer unchanged.
strip=lambda s:re.sub(r'static const Run k(?:LogoSplash|LogoCompact)\[\] = \{.*?\n\};','<LOGO>',s,flags=re.S)
assert strip(old)==strip(new)
out.write_text(new)
