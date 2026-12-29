#!/usr/bin/env python3
"""Compose real native scaler captures in the viewing orientation; offline."""
from PIL import Image,ImageDraw,ImageChops
from pathlib import Path
root=Path(__file__).resolve().parents[1]
src=root/'assets/nocturne_tutorial_original'
W,H=224,112
def panel(im,paths,portrait):
    # Display only native captured pixels, with thin neutral bezels.
    # Screens rendered at physical proportional sizes before uniform scaling.
    a=Image.open(src/(paths[0]+'.ppm')).convert('RGB')
    b=Image.open(src/(paths[1]+'.ppm')).convert('RGB') if paths[1] else None
    if portrait:
        totalw=a.width+(0 if b is None else b.width+14);totalh=max(a.height,b.height if b else 0)
    else:
        totalw=max(a.width,b.width if b else 0);totalh=a.height+(0 if b is None else b.height+14)
    scale=min((W-14)/totalw,(H-8)/totalh)
    aw,ah=round(a.width*scale),round(a.height*scale);bw,bh=(round(b.width*scale),round(b.height*scale)) if b else (0,0)
    gap=5
    def screen(pic,x,y,w,h):
        d=ImageDraw.Draw(im);d.rounded_rectangle((x-2,y-2,x+w+1,y+h+1),radius=2,fill=(61,46,54),outline=(139,87,97))
        im.paste(pic.resize((w,h),Image.Resampling.LANCZOS),(x,y))
    if portrait:
        x=(W-aw-(bw+gap if b else 0))//2;y=(H-ah)//2
        screen(a,x,y,aw,ah)
        if b:screen(b,x+aw+gap,(H-bh)//2,bw,bh)
    else:
        y=(H-ah-(bh+gap if b else 0))//2
        screen(a,(W-aw)//2,y,aw,ah)
        if b:screen(b,(W-bw)//2,y+ah+gap,bw,bh)
    return im
names=[('normal','normal_bottom',True),('horizontal','horizontal_bottom',False),('book_top','book_bottom',True),('dual_top','dual_bottom',False)]
out=[];bounds=[]
for k,(a,b,portrait) in enumerate(names):
    im=panel(Image.new('RGB',(W,H),(15,12,16)),(a,b),portrait)
    im.save(src/f'demo-{k}.png');bounds.append(ImageChops.difference(im,Image.new('RGB',im.size,(15,12,16))).getbbox());out.append([((r>>3)<<11)|((g>>2)<<5)|(b>>3) for r,g,b in im.getdata()])
h=root/'include/visual/nocturne_reading_demo.h'
with h.open('w') as f:
    f.write('#pragma once\n#include <cstdint>\n// Generated from native reader scaler/geometry captures of original Midnight Platform artwork; see THIRD_PARTY_NOTICES.md.\nnamespace nocturne_reading_demo {\n')
    f.write(f'constexpr int Width={W}, Height={H};\n')
    f.write('static constexpr int Bounds[4][4]={'+','.join('{'+','.join(map(str,b))+'}' for b in bounds)+'};\n')
    f.write('static constexpr uint16_t Pixels[4][Width*Height]={\n')
    for data in out:
        f.write('{\n');f.write('\n'.join(','.join(f'0x{v:04x}' for v in data[i:i+24])+',' for i in range(0,len(data),24)));f.write('\n},\n')
    f.write('};\n}\n')
