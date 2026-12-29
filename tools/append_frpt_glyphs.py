#!/usr/bin/env python3
"""Append Latin French/Portuguese characters without altering existing glyph indices,
advances, or pixel masks. Raster fonts use the same licensed faces as their original
generators. Requires Pillow and the original DejaVu/Liberation fonts."""
import re,json
from pathlib import Path
from PIL import Image,ImageFont,ImageDraw
R=Path(__file__).resolve().parents[1]
CPS=[0xB7]+list(map(ord,'ÀÂÃÄÇÈÊËÌÎÏÒÔÕÖÙÛŸàâãäçèêëìîïòôõöùûÿŒœ'))
root=R/'include/manga_type.h';src=root.read_text()
g=dict(enumerate(range(32,127)));g.update({int(i):int(cp,16) for cp,i in re.findall(r'case 0x([A-Fa-f0-9]+):return (\d+);',src)})
if all(cp in g.values() for cp in CPS):
 print('Already appended');raise SystemExit(0)
assert len(g)==177 and all(cp not in g.values() for cp in CPS)
def fontfile(face):
 return str(Path('/usr/share/fonts/truetype')/('liberation' if face.startswith('Liberation') else 'dejavu')/(face+'.ttf'))
def append_arrays(src,name,face,size,pad,baseline,height,stride,tracking=0):
 f=ImageFont.truetype(fontfile(face),size);adv=[];data=[]
 for cp in CPS:
  c=chr(cp);im=Image.new('L',(stride,height),0);ImageDraw.Draw(im).text((pad,baseline),c,font=f,anchor='ls',fill=255)
  assert im.getbbox(),(name,c)
  adv.append(max(1,round(f.getlength(c)+tracking)));data.extend(im.getdata())
 for suffix,arr,old in [('A',adv,177),('M',data,177*height*stride)]:
  m=re.search(r'(static const unsigned char '+name+suffix+r'\[\]\s*=\s*\{)([\d,\s]+)(\};)',src)
  assert m,(name,suffix)
  assert len(re.findall(r'\d+',m.group(2)))==old,(name,suffix)
  joined=m.group(2).rstrip().rstrip(',')+',\n  '
  joined+=',\n  '.join(','.join(map(str,arr[i:i+48])) for i in range(0,len(arr),48))
  src=src[:m.start(2)]+joined+',\n'+src[m.end(2):]
 return src
for name,h,st,size,baseline in [('small',15,15,12,10),('large',27,27,20,21),('logo',38,38,28,32)]:
 src=append_arrays(src,name,'DejaVuSansCondensed',size,1,baseline,h,st)
src=src.replace('  case 0x0451:return 176;', '  case 0x0451:return 176;\n'+''.join(f'  case 0x{cp:X}:return {177+i};\n' for i,cp in enumerate(CPS)))
root.write_text(src)
for file in ['nocturne_fonts','nocturne_reference_fonts']:
 p=R/f'include/visual/{file}.h';s=p.read_text();manifest=p.with_suffix('.json')
 spec=json.loads(manifest.read_text())
 for x in spec:
  s=append_arrays(s,x['name'],x['face'],x['font_size'],x['left_pad'],x['baseline'],x['height'],x['stride'],x['tracking'])
  x['bytes']+=len(CPS)* (1+x['height']*x['stride'])
 p.write_text(s);manifest.write_text(json.dumps(spec,indent=2)+'\n')
p=R/'include/visual/nocturne_tour_fonts.h';s=p.read_text()
for n,face,size in [('body15','LiberationSans-Regular',15),('body13','LiberationSans-Regular',13),('bold15','LiberationSans-Bold',15)]:
 f=ImageFont.truetype(fontfile(face),size);b=[f.getbbox(chr(g[i]),anchor='ls')for i in g]
 pad=-min(0,min(a[0]for a in b));top=min(0,min(a[1]for a in b));bottom=max(a[3]for a in b);stride=pad+max(a[2]for a in b)
 s=append_arrays(s,n,face,size,pad,-top,bottom-top,stride)
p.write_text(s)
print('Glyph count:',177+len(CPS))
