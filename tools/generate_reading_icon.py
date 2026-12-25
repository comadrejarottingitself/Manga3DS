#!/usr/bin/env python3
"""Convert the user's exact original reading mascot into native 3DS icon PNGs.
No generative art, redrawing, text overlays or interpolation blur. 48/24 sizes
are sampled independently from the original 8x pixel-art grid.
"""
from pathlib import Path
from PIL import Image, ImageDraw

ROOT=Path(__file__).resolve().parents[1]
source=ROOT/'assets/nocturne_original/mascota_original.webp'
out=ROOT/'assets/release'
original=Image.open(source).convert('RGBA')
assert original.size==(656,632), 'Unexpected original mascot dimensions'
# Original silhouette/alpha pixels align exactly to an 8x grid. Restore that
# logical art grid; crop transparent margin only, retain all pose anatomy.
pose=original.resize((82,79),Image.Resampling.NEAREST)
pose=pose.crop(pose.getbbox()); assert pose.size==(78,75)

def background(size):
    im=Image.new('RGB',(size,size),'#090809')
    # One dark Nocturne diagonal, no gradients, frames, titles or effects.
    diag=[(31,0),(47,0),(47,47),(8,47)] if size==48 else [(15,0),(23,0),(23,23),(4,23)]
    ImageDraw.Draw(im).polygon(diag,fill='#261920')
    return im

def compose(sprite,size):
    im=background(size)
    im.paste(sprite,((size-sprite.width)//2,(size-sprite.height)//2),sprite)
    return im

# Leave 2 physical pixels at the sides of the large icon, no crop of the pot
# handle, feet, tail or white book.
large=pose.resize((44,42),Image.Resampling.NEAREST)
compose(large,48).save(out/'manga-reading-icon.png')
# At 24, independently sample centres with a vertical phase -0.35 native
# output pixel. Comparing nine sampling phases favored this one for preserving
# both eyes, readable book and handle while retaining the whole pose. Every
# colored sprite pixel is copied from the original, not hand-invented.
small=Image.new('RGBA',(22,21)); target=small.load(); pixels=pose.load()
for y in range(21):
    for x in range(22):
        sx=max(0,min(pose.width-1,int((x+.5)*pose.width/22)))
        sy=max(0,min(pose.height-1,int((y+.5-.35)*pose.height/21)))
        target[x,y]=pixels[sx,sy]
compose(small,24).save(out/'manga-reading-icon-24.png')
