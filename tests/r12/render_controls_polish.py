#!/usr/bin/env python3
"""Exercise exact production control-entry and event/draw functions against
instrumented Text/Prefs/App shims. Font raster uses the project's real 12/14/18px
LiberationSans via Pillow; helper geometry and rendering are production C++.
Writes separate top 400x240 / bottom 320x240 captures, not hardware screenshots.
"""
from pathlib import Path
from PIL import Image,ImageFont,ImageDraw
import os,subprocess,sys,tempfile
root=Path(__file__).resolve().parents[2]
out=Path(sys.argv[1]).resolve();out.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory() as td:
 t=Path(td);alpha=[];glyphs=[];fonts=[]
 for size in (12,14,18):
  font=ImageFont.truetype(str(root/'sdmc/3ds/3dslibris/font/LiberationSans-Regular.ttf'),size);asc,desc=font.getmetrics();first=len(glyphs)
  for cp in list(range(32,127))+list(range(160,256))+list(range(0x400,0x460)):
   ch=chr(cp);l,top,r,b=font.getbbox(ch,anchor='ls');w=r-l;h=b-top;start=len(alpha)
   if w>0 and h>0:
    im=Image.new('L',(w,h));ImageDraw.Draw(im).text((-l,-top),ch,font=font,fill=255,anchor='ls');alpha.extend(im.get_flattened_data() if hasattr(im,'get_flattened_data') else im.getdata())
   glyphs.append((cp,l,top,w,h,round(font.getlength(ch)),start))
  fonts.append((size,asc,desc,first,len(glyphs)-first))
 (t/'controls_font_fixture.inc').write_text('struct ControlsGlyph{unsigned cp;int ox,oy,w,h,advance;unsigned offset;};\nstruct ControlsFont{int size,ascent,descent;unsigned start,count;};\nstatic const ControlsFont controls_fonts[]={%s};\nstatic const unsigned char controls_alpha[]={%s};\nstatic const ControlsGlyph controls_glyphs[]={%s};\n'%(','.join('{'+','.join(map(str,f))+'}' for f in fonts),','.join(map(str,alpha)),','.join('{'+','.join(map(str,g))+'}' for g in glyphs)))
 source=(root/'source/settings/app_prefs.cpp').read_text()
 def emit(name,a,b):
  start=source.index(a);end=source.index(b,start+len(a));(t/name).write_text(source[start:end])
 emit('controls-polish-entry.inc','static bool EnsureControlsFramebufferFormat()','void SettingsController::ToggleCurrentBookMobiLineWrapFix()')
 emit('controls-polish-event.inc','void SettingsController::ControlsDraw()','void SettingsController::PrefsIncreasePixelSize()')
 env=dict(os.environ);env.update(CONTROLS_OUT=str(out),CONTROLS_TMP=str(t),CXXFLAGS='-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer',LDFLAGS='-fsanitize=address,undefined',DSLIBRIS_TEST_CACHE='0',TMPDIR=str(t));env.setdefault('ASAN_OPTIONS','detect_leaks=0')
 cmd='''set -euo pipefail
source tests/test_build.sh
build_test controls_polish -- -I"$CONTROLS_TMP" -Itests/r12/controls_fixture -Itests/stubs -Iinclude -Ithird_party/utf8proc -Ithird_party/libunibreak/src tests/r12/test_controls_polish.cpp source/shared/text_unicode_utils.cpp source/reader/reader_custom_bindings.cpp
'''
 subprocess.run(['bash','-lc',cmd],cwd=root,env=env,check=True)
for p in sorted(out.glob('controls-*.ppm')):
 im=Image.open(p);assert im.size==((400,240) if p.stem.endswith('-top') else (320,240));im.save(p.with_suffix('.png'))
