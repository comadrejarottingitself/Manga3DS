#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <string>
#include <vector>
#include "manga_translations.h"
#include "manga_type.h"
#include "visual/framebuffer_guard.h"
#include "visual/nocturne_reference_fonts.h"
#include "visual/nocturne_v4_engine.h"
#include "visual/icons.h"
#include "visual/tutorial.h"
#include "visual/animation.h"
#include "visual/nocturne_candidate_clipset_old.h"
#include "visual/nocturne_original_art.h"
#include "visual/nocturne_legal_layout.h"
#include "app/version.h"
using u8=uint8_t;using u16=uint16_t;using u32=uint32_t;using u64=uint64_t;
enum gfxScreen_t{GFX_TOP,GFX_BOTTOM};enum{GFX_LEFT};enum{GSP_BGR8_OES,GSP_RGB565_OES};
enum{KEY_B=1,KEY_START=2,KEY_RIGHT=4,KEY_R=8,KEY_DOWN=16,KEY_A=32,KEY_LEFT=64,KEY_L=128,KEY_UP=256,KEY_TOUCH=512};
struct touchPosition {u16 px=0,py=0;};static void hidTouchRead(touchPosition*){}
static std::array<u8,400*240*3+32> top;static std::array<u8,320*240*3+32> bottom;
static bool bad=false; static bool gfxIsWide(){return false;}
static int gfxGetScreenFormat(gfxScreen_t s){return bad&&s==GFX_BOTTOM?GSP_RGB565_OES:GSP_BGR8_OES;}
static u8* gfxGetFramebuffer(gfxScreen_t s,int,u16*w,u16*h){if(w)*w=240;if(h)*h=s==GFX_TOP?400:320;return s==GFX_TOP?top.data()+16:bottom.data()+16;}
static u64 osGetTime(){return 1000;}static bool aptMainLoop(){return false;}static void hidScanInput(){}static int hidKeysDown(){return 1;}static int hidKeysDownRepeat(){return 0;}
static void gfxFlushBuffers(){}static void gfxSwapBuffers(){}static void gspWaitForVBlank(){}
namespace paths{static const std::string& GetSdmcBase(){static const std::string x="/tmp/none";return x;}}
namespace m3 {
using namespace std;using List=vector<string>;using locale::Lang;static Lang uiLang=Lang::Es;static bool stop=false;
static string tr(const string&s){return locale::Translate(uiLang,s);}
static int pick(string,const List&,int&,string){return -1;}
#include "manga_canvas.inc"
#include "manga_nocturne_common.inc"
#include "manga_third_party_ui.inc"
}
static void guards(){for(int i=0;i<16;++i){assert(top[i]==0xa5&&bottom[i]==0xa5);assert(top[top.size()-1-i]==0xa5&&bottom[bottom.size()-1-i]==0xa5);}}
static void save(const std::string&path,gfxScreen_t s){auto p=gfxGetFramebuffer(s,0,nullptr,nullptr);int w=s==GFX_TOP?400:320;std::ofstream f(path,std::ios::binary);f<<"P6\n"<<w<<" 240\n255\n";for(int y=0;y<240;y++)for(int x=0;x<w;x++){const u8*d=p+3*(x*240+239-y);f.put(d[2]);f.put(d[1]);f.put(d[0]);}assert(f.good());}
int main(int argc,char**argv){assert(argc==3);using namespace m3;top.fill(0xa5);bottom.fill(0xa5);bad=true;nvLegalPage("test",{"test"},0);assert(std::all_of(top.begin(),top.end(),[](u8 b){return b==0xa5;})&&std::all_of(bottom.begin(),bottom.end(),[](u8 b){return b==0xa5;}));bad=false;
 auto wrap=[](const std::string&text){return nocturne_legal::wrap(text,300,[&](const std::string&s,size_t begin,size_t end){size_t p=begin;unsigned cp=Canvas::nextCodepoint(s,p);(void)end;return int(NFont::ui11.advance[Canvas::glyphIndex(cp)]);});};
 for(auto lang:{Lang::Es,Lang::En,Lang::Ru}){uiLang=lang;auto lines=wrap(nvLegalSummary());nvLegalPage(tr("Copyright y licencias"),lines,0);guards();auto tag=lang==Lang::Es?"es":lang==Lang::En?"en":"ru";save(std::string(argv[1])+"/legal-"+tag+"-top.ppm",GFX_TOP);save(std::string(argv[1])+"/legal-"+tag+"-bottom.ppm",GFX_BOTTOM);assert(!lines.empty());}
 std::ifstream f(argv[2],std::ios::binary);std::string text((std::istreambuf_iterator<char>(f)),{});assert(!text.empty());uiLang=Lang::Es;auto lines=wrap(text);int end=nocturne_legal::pageCount(lines.size())-1;nvLegalPage("GNU AGPL 3.0+",lines,end);guards();save(std::string(argv[1])+"/legal-full-last-top.ppm",GFX_TOP);save(std::string(argv[1])+"/legal-full-last-bottom.ppm",GFX_BOTTOM);std::puts("PASS: native legal UI three locales, full license tail, RGB565 guard, canaries");}
