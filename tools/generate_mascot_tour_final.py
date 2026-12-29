#!/usr/bin/env python3
"""Approved mascot variations: shared immutable RGBA4444 runs + sparse pose replacements.
Two real tilted full frames for greeting/celebration; local eye/page variants share base.
"""
from pathlib import Path
from PIL import Image,ImageDraw
from itertools import groupby
import math,sys,hashlib,json
import numpy as np
ROOT=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).parent
master=Image.open(ROOT/'MascotMaster.png').convert('RGBA'); base=np.array(master); H,W=base.shape[:2]; yy,xx=np.mgrid[:H,:W]
ink=np.array([40,17,9],dtype=float); red=np.array([239,36,51],dtype=float); white=np.array([255,255,255.],dtype=float)
def blend(a,mask,color):
 mask=np.clip(mask,0,1);a[:,:,:3]=np.rint(a[:,:,:3]*(1-mask[:,:,None])+np.array(color)[None,None,:]*mask[:,:,None]).astype('uint8')
def eyes(a,kind):
 if kind=='original':return
 for cx,cy,rx,ry in [(315,211.8,43.7,43.8),(415.5,212.4,44.0,43.8)]:
  # Stay within approved dark eye outline; replace just the lower white/pupil.
  d=(1-np.sqrt(((xx-cx)/rx)**2+((yy-cy)/ry)**2))*min(rx,ry)
  inner=np.clip(d+.7,0,1)*np.clip(yy-215,0,1)
  if kind=='blink':
   blend(a,inner,red)
   continue
  blend(a,inner,white)
  gaze={'read':(0,20),'left':(-28,9),'right':(30,9),'think':(5,3),'surprise':(0,8),'sad':(-8,23),'talk':(27,10)}[kind]
  px=cx+gaze[0];py=cy+gaze[1]
  pupil=np.clip((11.3-np.sqrt((xx-px)**2+(yy-py)**2))+.7,0,1)*inner
  blend(a,pupil,ink)
def page(a):
 # A small hand-drawn folded page on the blank book, not a story image.
 im=Image.fromarray(a);s=Image.new('RGBA',im.size);d=ImageDraw.Draw(s)
 # Fold within the right white page, excluding the paw and black rim.
 d.polygon([(318,368),(329,355),(366,347),(353,375),(326,392)],fill=(220,221,222,255))
 d.line([(318,368),(326,392),(353,375),(366,347)],fill=(75,64,61,255),width=3,joint='curve');im.alpha_composite(s);return np.array(im)
variants=[('Original','original',0,1,False,0),('Reading','read',0,1,False,0),('Welcome','right',-2,.98,False,0),('Talk','talk',0,1,False,0),('Smile','blink',0,1,False,0),('Surprise','surprise',0,1,False,0),('Think','think',0,1,False,0),('Left','left',0,1,False,0),('Right','right',0,1,False,0),('Celebrate','right',-2,1.03,False,-3),('Sad','sad',0,1,False,0),('Sleep','blink',0,1,False,0),('Page','read',0,1,True,0),('Blink','blink',0,1,False,0),('Carry','original',0,1,False,0)]
poses={}
for name,look,tilt,squash,fold,dy in variants:
 a=base.copy();eyes(a,look)
 if fold:a=page(a)
 im=Image.fromarray(a)
 if squash!=1:im=im.resize((W,round(H*squash)),Image.Resampling.LANCZOS)
 if tilt:im=im.rotate(tilt,resample=Image.Resampling.BICUBIC,expand=True)
 im=im.crop(im.getbbox());poses[name]=(im,dy)
# External artist-approved sheet: six complete separate silhouettes, not pupil shifts.
external={'Welcome','Talk','Think','Smile','Carry','Celebrate'}
for name in external:
 im=Image.open(ROOT/(name+'.png')).convert('RGBA'); poses[name]=(im.crop(im.getbbox()),0)
# Opposite facing pose for browsing tab strips, matching natural turn.
poses['Left']=(poses['Talk'][0].transpose(Image.Transpose.FLIP_LEFT_RIGHT),0)
external.add('Left')
def fit(im,dy,n):
 p=im.copy();p.thumbnail((n-6 if n==136 else n-2,n-6 if n==136 else n-2),Image.Resampling.LANCZOS)
 canvas=Image.new('RGBA',(n,n));canvas.alpha_composite(p,((n-p.width)//2,min(n-p.height,max(0,n-p.height-3+dy))))
 return canvas
def packed(im):
 a=(np.asarray(im,dtype=np.uint16)+8)//17;np.minimum(a,15,out=a);r,g,b,l=np.moveaxis(a,-1,0);v=l<<12|r<<8|g<<4|b;v[l==0]=0;return list(map(int,v.ravel()))
def encode(p):return [(sum(1 for _ in it),pix) for pix,it in groupby(p)]
lines=['#pragma once','#include <stdint.h>','// Original mascot and six full-body poses based on the approved reference. Shared RGBA4444 runs + sparse exact replacements, no heap.','namespace nocturne_polish_art {','enum class Pose:uint8_t{'+','.join(poses)+',Count};','enum{Size=136};','struct Run { uint16_t count,pixel; };','struct Patch { uint16_t index,pixel; };']
manifest=[];symbols={}; full={'Original'}|external
for n in [136,80,40]:
 data={}; sprites={}
 for name,(im,dy) in poses.items():
  if n!=136 and name not in ('Original','Reading','Blink'):continue
  sprite=fit(im,dy,n);p=ROOT/f'{name.lower()}-{n}.png';sprite.save(p); data[name]=packed(sprite)
 for name,p in data.items():
  sym=f'k{name}{n}';runs=encode(p); assert sum(k for k,_ in runs)==n*n
  if name in full or name=='Original': kind='Run'; vals=runs;base_sym=sym;patch_sym='nullptr';patchn='0'
  else:
   kind='Patch';vals=[(i,v) for i,v in enumerate(p) if v!=data['Original'][i]];base_sym=f'kOriginal{n}';patch_sym=sym;patchn=f'unsigned(sizeof({sym})/sizeof(Patch))'
  if vals:lines.append(f'static const {kind} {sym}[] = {{');lines += ['  '+','.join('{%d,0x%04x}'%r for r in vals[i:i+10])+',' for i in range(0,len(vals),10)];lines.append('};')
  else:patch_sym='nullptr';patchn='0'
  symbols[(name,n)]=(base_sym,patch_sym,patchn)
  manifest.append({'pose':name,'size':n,'storage':kind,'entries':len(vals),'bytes':len(vals)*4})
lines += ['struct Runs{const Run* p;unsigned n;const Patch* patch;unsigned patches;};','inline Runs Frame(Pose p){switch(p){']
for name in poses:
 b,p,pn=symbols[(name,136)];lines.append(f'case Pose::{name}:return {{{b},unsigned(sizeof({b})/sizeof(Run)),{p},{pn}}};')
lines+=['default:return {nullptr,0,nullptr,0};}}','inline Runs FrameSmall(Pose p,int size){if(size==80){switch(p){']
for n in [80,40]:
 for name in ['Blink','Reading','Original']:
  b,p,pn=symbols[(name,n)];lab=f'case Pose::{name}' if name!='Original' else 'default';lines.append(f'{lab}:return {{{b},unsigned(sizeof({b})/sizeof(Run)),{p},{pn}}};')
 lines+=['}}switch(p){' if n==80 else '}}']
lines += ['template<class C> inline void DrawSpan(C& c,unsigned at,unsigned count,unsigned v,int dim,int x,int y,int opacity){const unsigned a=((v>>12)&15u)*17u*unsigned(opacity)/255u;if(!a)return;const int col=int((((v>>8)&15u)*17u)<<16 | (((v>>4)&15u)*17u)<<8 | ((v&15u)*17u));for(unsigned j=0;j<count;++j,++at)c.pixel(x+int(at%unsigned(dim)),y+int(at/unsigned(dim)),col,int(a));}', 'template<class C> inline void DrawRuns(C& c,Runs r,int dim,int x,int y,int opacity){if(opacity<=0||opacity>255)return;unsigned at=0,k=0;for(unsigned i=0;i<r.n;++i){const unsigned v=r.p[i].pixel,end=at+r.p[i].count;while(k<r.patches&&r.patch[k].index<end){unsigned j=r.patch[k].index;DrawSpan(c,at,j-at,v,dim,x,y,opacity);DrawSpan(c,j,1,r.patch[k].pixel,dim,x,y,opacity);at=j+1;++k;}DrawSpan(c,at,end-at,v,dim,x,y,opacity);at=end;}}','template<class C> inline void Draw(C& c,Pose pose,int x,int y,int opacity=255){DrawRuns(c,Frame(pose),136,x,y,opacity);}','template<class C> inline void DrawSmall(C& c,Pose pose,int x,int y,int size){if(size!=40&&size!=80)return;DrawRuns(c,FrameSmall(pose,size),size,x,y,255);}','} // namespace nocturne_polish_art']
(ROOT/'nocturne_polish_art.h').write_text('\n'.join(lines)+'\n');(ROOT/'nocturne_polish_art.json').write_text(json.dumps({'status':'approved master, six whole-body pose variations; shared base and exact sparse replacements','master_sha256':hashlib.sha256((ROOT/'MascotMaster.png').read_bytes()).hexdigest(),'bytes':sum(x['bytes'] for x in manifest),'poses':manifest},indent=2));print('Packed pose bytes',sum(x['bytes'] for x in manifest))
sheet=Image.new('RGBA',(5*152,3*165),'#19161e');d=ImageDraw.Draw(sheet)
for i,name in enumerate(poses):
 p=Image.open(ROOT/f'{name.lower()}-136.png');x=i%5*152;y=i//5*165;sheet.alpha_composite(p,(x+8,y));d.text((x+10,y+140),name,fill='white')
sheet.save(ROOT/'pose-sheet.png')
