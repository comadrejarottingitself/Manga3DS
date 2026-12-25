#!/usr/bin/env python3
"""Original mascot minicomic. No downloaded or third-party manga pages."""
from PIL import Image, ImageDraw, ImageFont, ImageOps
from pathlib import Path
import zipfile
root=Path(__file__).resolve().parents[1]
out=root/'assets/nocturne_demo';out.mkdir(exist_ok=True)
font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',34)
tiny=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',20)
original=root/'assets/nocturne_original/mascota_original.webp'
def portrait(name, width, height):
    p=original if name=='original' else root/'assets/nocturne_candidate'/f'{name}.png'
    src=Image.open(p).convert('RGBA')
    src=src.crop(src.getbbox())
    scale=min(width/src.width,height/src.height)
    src=src.resize((max(1,round(src.width*scale)),max(1,round(src.height*scale))),Image.Resampling.NEAREST)
    gray=ImageOps.grayscale(src)
    # Reserve black and off-white, preserve contrast in the original mascot.
    gray=ImageOps.autocontrast(gray)
    rgba=Image.merge('RGBA',(gray,gray,gray,src.getchannel('A')))
    return rgba
def panel(page,box,name,look):
    x,y,x2,y2=box;w=x2-x;h=y2-y
    card=Image.new('RGBA',(w,h),(245,242,233,255));d=ImageDraw.Draw(card)
    if look==0:
        d.rectangle((0,0,w,h),fill=(34,34,39))
        for a in range(-h,w,30):
            d.line((a,0,a+h,h),fill=(58,58,63),width=2)
        d.ellipse((w//2-100,-25,w//2+100,175),fill=(228,228,222))
        for a in range(0,w,20):d.line((a,h-20,a+12,h),fill=(158,158,158),width=2)
    elif look==1:
        for i in range(0,w,24):
            for j in range(0,h,24):d.ellipse((i,j,i+4,j+4),fill=(140,140,145))
        d.polygon([(0,h),(w,0),(w,h)],fill=(45,45,50))
    else:
        d.rectangle((0,0,w,h),fill=(216,216,211))
        for ax in range(0,w,55):
            d.rectangle((ax,0,ax+42,h//3),fill=(70,70,75))
            for bx in range(ax+6,ax+40,13):
                d.line((bx,6,bx,h//3-6),fill=(238,238,229),width=5)
        d.rectangle((0,h-20,w,h),fill=(50,50,53))
    src=portrait(name,w-28,h-18);card.alpha_composite(src,((w-src.width)//2,(h-src.height)//2))
    d=ImageDraw.Draw(card);d.rectangle((1,1,w-2,h-2),outline=(10,10,12),width=5)
    page.paste(card,(x,y),card)
def page(n,names):
    im=Image.new('RGB',(600,900),(248,247,240));d=ImageDraw.Draw(im)
    d.text((24,12),'NOCTURNE',font=font,fill=(16,16,19))
    d.text((475,25),f'{n:02d}',font=tiny,fill=(25,25,30))
    panel(im,(24,65,576,404),names[0],(n-1)%3)
    panel(im,(24,418,296,655),names[1],1)
    panel(im,(308,418,576,655),names[2],2)
    panel(im,(24,669,576,858),names[3],0)
    d.text((25,870),'MANGA3DS  •  ORIGINAL DEMO',font=tiny,fill=(25,25,30))
    im.save(out/f'{n:02d}.png',optimize=True)
    with (out/f'{n:02d}.rgb565').open('wb') as f:
        import struct
        for r,g,b in im.getdata(): f.write(struct.pack('<H',((r>>3)<<11)|((g>>2)<<5)|(b>>3)))
for i,p in enumerate([('original','think','page','reading'),('page','reading','smile','original'),('smile','think','reading','welcome')],1):page(i,p)
with zipfile.ZipFile(out/'Manga3DS-Nocturne-Demo.cbz','w',zipfile.ZIP_STORED) as z:
    for n in range(1,4):z.write(out/f'{n:02d}.png',f'{n:02d}.png')
