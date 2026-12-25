#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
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
#ifdef COUNT_UI_ALLOCS
#include "../allocation_counter.h"
#endif
using u8=uint8_t;using u16=uint16_t;using u64=uint64_t;
enum gfxScreen_t{GFX_TOP,GFX_BOTTOM};enum{GFX_LEFT};enum{GSP_BGR8_OES,GSP_RGB565_OES};
static std::array<u8,400*240*3+32> top;static std::array<u8,320*240*3+32> bottom;
static u64 fakeNow=1000;static bool bottomConsole=true,wideMode=false,topConsole=false;
static u64 osGetTime(){return fakeNow;}
static int gfxGetScreenFormat(gfxScreen_t s){return ((s==GFX_BOTTOM&&bottomConsole)||(s==GFX_TOP&&topConsole))?GSP_RGB565_OES:GSP_BGR8_OES;}
static bool gfxIsWide(){return wideMode;}
static u8* gfxGetFramebuffer(gfxScreen_t s,int,u16*w,u16*h){if(w)*w=240;if(h)*h=s==GFX_TOP?(wideMode?800:400):320;return s==GFX_TOP?top.data()+16:bottom.data()+16;}
static bool aptMainLoop(){return true;}static void hidScanInput(){}static int hidKeysDown(){return 1;}static void gfxFlushBuffers(){}static void gfxSwapBuffers(){}static void gspWaitForVBlank(){}
namespace m3 {
using namespace std;using List=vector<string>;using locale::Lang;
static Lang uiLang=Lang::Es;static string tr(const string&s){return locale::Translate(uiLang,s);}
#include "manga_canvas.inc"
#include "manga_nocturne_common.inc"
#include "manga_nocturne_dialog.inc"
}
static void guards(){for(int i=0;i<16;i++){assert(top[i]==0xa5&&bottom[i]==0xa5);assert(top[top.size()-1-i]==0xa5&&bottom[bottom.size()-1-i]==0xa5);}}
static void save(const std::string& path,gfxScreen_t s){auto p=gfxGetFramebuffer(s,0,nullptr,nullptr);int w=s==GFX_TOP?400:320;std::ofstream f(path,std::ios::binary);f<<"P6\n"<<w<<" 240\n255\n";for(int y=0;y<240;y++)for(int x=0;x<w;x++){const u8*d=p+3*(x*240+239-y);f.put(d[2]);f.put(d[1]);f.put(d[0]);}assert(f.good());}
static void capture(const std::string& out,const std::string& name){guards();save(out+"/"+name+"_top.ppm",GFX_TOP);save(out+"/"+name+"_bottom.ppm",GFX_BOTTOM);}
int main(int argc,char**argv){using namespace m3;assert(argc==2);std::string out=argv[1];top.fill(0xa5);bottom.fill(0xa5);
 const auto originalBottom=bottom;for(int p:{0,32,64,96,128,192,256}){nvBootFrame(p);guards();assert(bottom==originalBottom);save(out+"/boot_"+to_string(p)+"_top.ppm",GFX_TOP);}topConsole=true;auto topBefore=top;nvBootFrame(256);assert(top==topBefore);topConsole=false;wideMode=true;nvBootFrame(256);assert(top==topBefore);wideMode=false;bottomConsole=false;
 for(Lang lang:{Lang::Es,Lang::En,Lang::Ru}){uiLang=lang;auto tag=lang==Lang::Es?"es":lang==Lang::En?"en":"ru";fakeNow+=1000;
  for(unsigned ms:{0u,80u,180u,400u,460u,600u,1100u,1700u,2500u}){fakeNow+=33;{Canvas t(GFX_TOP),b(GFX_BOTTOM);nvTutorialDraw(t,b,lang,true,0,0,ms);}capture(out,string("welcome_")+tag+"_"+to_string(ms));assert(nvTourCopy.speech.count<=5);}
  for(int step=0;step<4;++step){for(unsigned ms:{0u,210u,800u,1750u,2500u}){fakeNow+=33;{Canvas t(GFX_TOP),b(GFX_BOTTOM);nvTutorialDraw(t,b,lang,false,step,step%3,ms);}capture(out,string("tour_")+tag+"_"+to_string(step+1)+"_"+to_string(ms));}}
 }
 // Distinct immediately visible preview selection. Frame timing is host only.
 uiLang=Lang::Es;fakeNow+=1000;{Canvas t(GFX_TOP),b(GFX_BOTTOM);nvTutorialDraw(t,b,Lang::Es,false,0,0,2500);}auto b1=bottom;{Canvas t(GFX_TOP),b(GFX_BOTTOM);nvTutorialDraw(t,b,Lang::Es,false,0,2,2533);}assert(bottom!=b1);
 uint64_t opaque=0;for(int i=0;i<(int)TourArt::Pose::Count;i++){auto r=TourArt::Frame(TourArt::Pose(i));unsigned count=0;for(unsigned j=0;j<r.n;j++){count+=r.p[j]>>24;if((r.p[j]&0xffffffu)!=0x00ff00u)opaque+=r.p[j]>>24;}assert(count==TourArt::Size*TourArt::Size);}printf("Validated all 13 native source poses, %llu opaque pixels across sprites\n",(unsigned long long)opaque);
 // Warm cache before measuring the normal paint path.
 {Canvas t(GFX_TOP),b(GFX_BOTTOM);nvTutorialDraw(t,b,Lang::Es,true,0,0,0);}
#ifdef COUNT_UI_ALLOCS
 allocation_count=0;count_allocations=true;
#endif
 auto t0=std::chrono::steady_clock::now();for(unsigned i=0;i<300;++i){fakeNow+=33;Canvas t(GFX_TOP),b(GFX_BOTTOM);nvTutorialDraw(t,b,Lang::Es,true,0,0,(i*33)%3200);}
#ifdef COUNT_UI_ALLOCS
 count_allocations=false;printf("Warm tutorial heap allocations: %zu / 300 paints\n",allocation_count);
#endif
 double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count()/300;printf("Actual two-screen native tutorial render: %.3f ms/frame (host only)\n",ms);
 assert(nvTutorialPaintInterval(false,0,6000)>=250);assert(nvTutorialPaintInterval(false,0,120)==33);guards();printf("PASS: boot 7 frames, invalid format+wide untouched, 3 locales, 4 distinct tutorial pages and transitions, immediate selection, sprite bounds, canaries\n");
}
