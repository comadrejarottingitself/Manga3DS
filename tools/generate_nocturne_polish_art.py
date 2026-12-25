#!/usr/bin/env python3
"""Convert original approved mascot and cleaned recovered candidate poses to pixel-perfect native artwork.
No new art/fabricated intermediates; RGBA source alpha is binary. RLE packed run 8-bit count/RGB888, reserved transparent sentinel (checked).
"""
from pathlib import Path
import itertools, json, hashlib, re
from PIL import Image,ImageFont,ImageDraw
import numpy as np
ROOT=Path(__file__).resolve().parents[1]
orig=ROOT/'assets/nocturne_original/mascota_original.webp';candidate=ROOT/'assets/nocturne_candidate';out=ROOT/'include/visual/nocturne_polish_art.h'
names=['Original','Reading','Welcome','Talk','Smile','Surprise','Think','Left','Right','Celebrate','Sad','Sleep','Page']
# 136×136 stage, pre-rasterized nearest-neighbour; preserves natural pixel art, no runtime resampling.
size=136;sentinel=0x00ff00
h=['// Native Nocturne polish asset conversion: original mascot + experimental cleaned poses.','// Exact RGB888, binary alpha, fixed run tables; no heap or dynamic atlas.','#pragma once','#include <stdint.h>','namespace nocturne_polish_art {','enum class Pose:uint8_t{'+','.join(names)+',Count};','enum{ Size=136 };'];manifest=[]
for n in names:
 p=orig if n=='Original' else candidate/(n.lower()+'.png');im=Image.open(p).convert('RGBA')
 if n=='Original':im=im.crop(im.getbbox())
 # Existing 96px candidate pose has common normalized anchor; keep full canvas.
 if n=='Original':im=im.resize((size,round(size*im.height/im.width)),Image.Resampling.NEAREST);bg=Image.new('RGBA',(size,size));bg.alpha_composite(im,((size-im.width)//2,size-im.height));im=bg
 else:im=im.resize((size,size),Image.Resampling.NEAREST)
 a=np.asarray(im,dtype=np.uint32);r,g,b,l=np.moveaxis(a,-1,0);assert np.all((l==0)|(l==255));rgb=(r<<16)|(g<<8)|b;assert not np.any((l>0)&(rgb==sentinel));rgb[l==0]=sentinel
 runs=[]
 for pix,items in itertools.groupby(rgb.flatten()):
  length=len(list(items))
  while length:
   part=min(length,255);runs.append((part<<24)|int(pix));length-=part
 assert sum(x>>24 for x in runs)==size*size
 h.append('static const uint32_t k'+n+'[] = {')
 for j in range(0,len(runs),8):h.append('  '+','.join('0x%08xu'%x for x in runs[j:j+8])+',')
 h.append('};');manifest.append(dict(pose=n,origin=p.relative_to(ROOT).as_posix(),input_sha256=hashlib.sha256(p.read_bytes()).hexdigest(),native_size=[size,size],bytes=len(runs)*4))
h.extend(['struct Runs{const uint32_t* p;unsigned n;};','inline Runs Frame(Pose p){switch(p){'])
for n in names:h.append(f' case Pose::{n}:return {{k{n},unsigned(sizeof(k{n})/sizeof(uint32_t))}};')
h.extend([' default:return {nullptr,0};}}','// Draw offsets/opacity from the native UI clock. No allocation, no hidden scale change.','template<class C> inline void Draw(C& c,Pose pose,int x,int y,int opacity=255){',' if(opacity<=0||opacity>255)return;const Runs r=Frame(pose);unsigned at=0;',' for(unsigned i=0;i<r.n;++i){const uint32_t v=r.p[i],col=v&0xffffffu;const unsigned count=v>>24;','  if(col==0x00ff00u){at+=count;continue;}','  for(unsigned j=0;j<count;++j,++at)c.pixel(x+int(at%Size),y+int(at/Size),int(col),opacity);',' }','}','} // namespace nocturne_polish_art']);out.write_text('\n'.join(h)+'\n');(out.parent/'nocturne_polish_art.json').write_text(json.dumps({'status':'original approved, twelve cleaned candidate old poses, not new final animation art','width':size,'height':size,'bytes':sum(x['bytes'] for x in manifest),'poses':manifest},indent=2)+'\n');print('Packed native RGB888 (all poses):',sum(x['bytes'] for x in manifest),'bytes')
# Matching actual CSS browser font: Liberation Sans Regular. Two compact body headlines.
base=(ROOT/'include/manga_type.h').read_text();g=dict(enumerate(range(32,127)));g.update({int(i):int(cp,16) for cp,i in re.findall(r'case 0x([A-Fa-f0-9]+):return (\d+);',base)});assert sorted(g)==list(range(177))
h=['// 177 exact baseline glyph indices; Liberation Sans fonts, SIL OFL in LICENSES.','#pragma once','#include "../manga_type.h"','namespace nocturne_tour_fonts {']
for n,face,size in [('body15','LiberationSans-Regular',15),('body13','LiberationSans-Regular',13),('bold15','LiberationSans-Bold',15)]:
 f=ImageFont.truetype('/usr/share/fonts/truetype/liberation/'+face+'.ttf',size);bbox=[f.getbbox(chr(g[i]),anchor='ls')for i in g];pad=-min(0,min(a[0]for a in bbox));top=min(0,min(a[1]for a in bbox));bottom=max(a[3]for a in bbox);stride=pad+max(a[2]for a in bbox);height=bottom-top;adv=[];data=bytearray()
 for i in g:
  c=chr(g[i]);mask=Image.new('L',(stride,height),0);ImageDraw.Draw(mask).text((pad,-top),c,font=f,anchor='ls',fill=255);data.extend(mask.tobytes());adv.append(max(1,round(f.getlength(c))))
 h.append('static const unsigned char '+n+'A[] = {'+','.join(map(str,adv))+'};');h.append('static const unsigned char '+n+'M[] = {')
 for j in range(0,len(data),48):h.append('  '+','.join(map(str,data[j:j+48]))+',')
 h.extend(['};',f'static const ink::Font {n}={{{height},{stride},{n}A,{n}M}};']);print(n,len(data)+len(adv))
h.append('} // namespace nocturne_tour_fonts');(out.parent/'nocturne_tour_fonts.h').write_text('\n'.join(h)+'\n')
