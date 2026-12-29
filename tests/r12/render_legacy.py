#!/usr/bin/env python3
"""Legacy Text menu host evidence from actual Button source and exact ControlsDraw.
Fixture uses project's browser font through Pillow, no emulated GPU/hardware."""
from pathlib import Path
import sys,os,subprocess,tempfile
from PIL import Image,ImageFont,ImageDraw
root=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]).resolve();out.mkdir(parents=True,exist_ok=True)
font=ImageFont.truetype(str(root/'sdmc/3ds/3dslibris/font/LiberationSans-Regular.ttf'),12)
asc,desc=font.getmetrics()
with tempfile.TemporaryDirectory() as t:
 t=Path(t);alpha=[];glyphs=[]
 for cp in list(range(32,127))+list(range(160,256))+list(range(0x400,0x460)):
  ch=chr(cp);l,top,r,b=font.getbbox(ch,anchor='ls');w=r-l;h=b-top
  start=len(alpha)
  if w>0 and h>0:
   im=Image.new('L',(w,h));ImageDraw.Draw(im).text((-l,-top),ch,font=font,fill=255,anchor='ls');alpha.extend(im.get_flattened_data() if hasattr(im,'get_flattened_data') else im.getdata())
  glyphs.append((cp,l,top,w,h,round(font.getlength(ch)),start))
 (t/'legacy_font_fixture.inc').write_text('struct LegacyGlyph{unsigned cp;int ox,oy,w,h,advance;unsigned offset;};\nstatic const int legacy_ascent=%d,legacy_descent=%d;\nstatic const unsigned char legacy_alpha[]={%s};\nstatic const LegacyGlyph legacy_glyphs[]={%s};\n'%(asc,desc,','.join(map(str,alpha)),','.join('{'+','.join(map(str,g))+'}' for g in glyphs)))
 source=(root/'source/settings/app_prefs.cpp').read_text();start=source.index('static int MeasurePrefixAdvance(');end=source.index('void SettingsController::ControlsResetDefaults()',start)
 chunk=source[start:end];assert 'void SettingsController::ControlsDraw()' in chunk;(t/'controls-draw-under-test.inc').write_text(chunk)
 # Production draw functions plus exact helpers and layout constants.
 def section(source,a,b):return source[source.index(a):source.index(b,source.index(a)+len(a))]
 lst=(root/'source/menus/paged_list_menu.cpp').read_text()
 lconst=section(lst,'static const int LIST_HEADER_X','static u16 ClampPageTarget')
 lfooter=section(lst,'void PagedListMenu::LayoutFooterButtons()','void PagedListMenu::Init()')
 ldraw=section(lst,'void PagedListMenu::Draw()','void PagedListMenu::HandleInput(')
 lpage=section(lst,'u16 PagedListMenu::GetPageStart','u16 PagedListMenu::GetPageForIndex')+section(lst,'u16 PagedListMenu::GetCurrentPage()','void PagedListMenu::SelectItem')
 (t/'paged-list-under-test.inc').write_text(lconst+lfooter+ldraw+lpage)
 fontsrc=(root/'source/settings/font.cpp').read_text()
 flayout=section(fontsrc,'static const int kRowX','static std::string BasenameOnly')
 ffooter=section(fontsrc,'static void LayoutFileFooterButtons','} // namespace')
 fdraw=section(fontsrc,'void FontMenu::draw()','void FontMenu::selectNext()')
 ftarget=section(fontsrc,'u8 FontMenu::getTargetPageCount()','void FontMenu::syncTargetPageToSelection()')
 (t/'font-draw-under-test.inc').write_text(flayout+ffooter+fdraw+ftarget)
 slider=(root/'source/menus/go_to_page_dialog.cpp').read_text()
 (t/'slider-draw-under-test.inc').write_text(section(slider,'struct GoToPagePopupLayout','static bool PointInRect')+section(slider,'void GoToPageDialog::Draw()','void GoToPageDialog::HandleTouch('))
 stats=(root/'source/app/stats_controller.cpp').read_text()
 helper=section(stats,'std::string Fit(Text','} // namespace')
 key=section(stats,'bool StatsController::BuildKey(','void StatsController::Load()')
 draw=section(stats,'void StatsController::Draw()','// App forwarding.')
 (t/'stats-draw-under-test.inc').write_text(helper+key+draw)
 info=(root/'source/app/app_menu_frames.cpp').read_text();info=info[info.index('void App::RunBookInfoFrame('):]
 (t/'bookinfo-geometry-under-test.inc').write_text(section(info,'  const int row_h','  Book *book ='))
 ix=info.index('  ts->SetScreen(ts->screenright);\n  ts->ClearScreen();\n  nocturne_legacy::field')
 end=info.index('  ts->SetStyle(saved_style);',ix)+len('  ts->SetStyle(saved_style);')
 (t/'bookinfo-draw-under-test.inc').write_text(info[ix:end])
 # Test build helper builds real Unicode/layout/bidi dependencies; isolate its output.
 env=dict(os.environ);env.update(LEGACY_OUT=str(out),LEGACY_TMP=str(t),CXXFLAGS='-O0 -g -fsanitize=address,undefined -fno-omit-frame-pointer',LDFLAGS='-fsanitize=address,undefined',DSLIBRIS_TEST_CACHE='0',TMPDIR=str(t));env.setdefault('ASAN_OPTIONS','detect_leaks=0')
 cmd='''set -euo pipefail
source tests/test_build.sh
build_test render_legacy -- -I"$LEGACY_TMP" -Itests/r12 -Itests/r12/legacy_fixture -Itests/stubs -Iinclude -Ithird_party/stb -Ithird_party/utf8proc -Ithird_party/libunibreak/src tests/r12/render_legacy.cpp source/ui/ui_button_skin.cpp source/ui/button.cpp source/core/stb_image_impl.cpp source/shared/text_unicode_utils.cpp source/shared/text_wrap_utils.cpp source/shared/text_layout_utils.cpp source/shared/text_bidi_utils.cpp source/shared/text_arabic_shaping.cpp source/reader/reader_custom_bindings.cpp source/settings/font_config_utils.cpp source/settings/go_to_page_slider_utils.cpp source/settings/prefs_button_context_utils.cpp source/stats/reading_stats.cpp source/settings/prefs_file_utils.cpp tests/stubs/mupdf_bidi_stub.cpp
'''
 # test_build.sh directly launches executable with no args. Use its build function
 # in a subprocess after providing target option as an environment variable.
 subprocess.run(['bash','-lc',cmd],cwd=root,env=env,check=True)
for p in sorted(out.glob('legacy-*.ppm')):Image.open(p).save(p.with_suffix('.png'))
