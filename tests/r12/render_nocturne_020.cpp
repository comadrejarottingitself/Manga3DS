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
int main(int argc,char**argv){using namespace m3;assert(argc==2||argc==3);if(argc==3)assert(nocturne_theme::Set(atoi(argv[2])));std::string out=argv[1];top.fill(0xa5);bottom.fill(0xa5);bottomConsole=false;
 uint64_t paints=0;double drawMs=0;uint64_t allocs=0;
 auto frame=[&](Lang l,const ITour::State&s,uint32_t now){fakeNow+=33;Canvas t(GFX_TOP),b(GFX_BOTTOM);nvTutorialDraw(t,b,l,s,now);guards();};
 auto key=[](uint16_t down,uint16_t held=0){ITour::Frame f;f.down=down;f.held=held;return f;};
 for(Lang lang:{Lang::Es,Lang::En,Lang::Ru}){
  uiLang=lang;string tag=lang==Lang::Es?"es":lang==Lang::En?"en":"ru";
  ITour::State g(true);for(unsigned at:{0u,80u,180u,400u,600u,1000u}){frame(lang,g,at);capture(out,"greeting_"+tag+"_01_"+to_string(at));}
  assert(ITour::update(g,key(ITour::A),1100)==ITour::Stay&&g.stage==1);for(unsigned at:{1100u,1200u,1400u,1650u,1900u,2500u,3400u}){frame(lang,g,at);capture(out,"greeting_"+tag+"_02_"+to_string(at));}
  for(int step=0;step<ITour::LessonCount;step++){
   ITour::State s(false,step);frame(lang,s,1000);capture(out,"lesson_"+tag+"_"+to_string(step+1)+"_initial");auto before=bottom;
   switch(step){case ITour::Explore:ITour::update(s,key(ITour::Right),1010);break;case ITour::Tabs:ITour::update(s,key(ITour::L),1010);break;case ITour::Search:ITour::update(s,key(ITour::X),1010);break;case ITour::ReadModes:ITour::update(s,key(ITour::Down|ITour::Right),1010);break;case ITour::Favorite:ITour::update(s,key(ITour::X),1010);break;case ITour::Download:ITour::update(s,key(ITour::Y,ITour::Y),1010);ITour::update(s,key(0),1140);break;default:ITour::update(s,key(ITour::Right),1010);break;}
   for(unsigned at:{1140u,1180u,1300u}){frame(lang,s,at);capture(out,"lesson_"+tag+"_"+to_string(step+1)+"_act_"+to_string(at));}
   if(step!=ITour::Support)assert(bottom!=before&&s.practiced);else assert(!s.practiced);
   if(step==ITour::ReadModes){assert(Canvas::width(nvTourCopy.modeAdvice,NFont::ui11)<=276);assert(Canvas::width(nvTourCopy.modeWarning,NFont::ui11)<=276);for(int mode=0;mode<4;mode++){s.focus=mode;frame(lang,s,1450+mode*300);capture(out,"mode_"+tag+"_"+to_string(mode));}}
   if(step==ITour::Download){ITour::update(s,key(ITour::Y,ITour::Y),1400);ITour::update(s,key(0,ITour::Y),1800);assert(s.multi);frame(lang,s,1800);capture(out,"download_"+tag+"_multi");ITour::update(s,key(ITour::Right),1850);ITour::update(s,key(ITour::A),1860);assert(s.count()==2);frame(lang,s,1910);capture(out,"download_"+tag+"_marked");ITour::update(s,key(ITour::Y),2000);assert(s.queued&&!s.multi);frame(lang,s,2060);capture(out,"download_"+tag+"_queue_sample");}
   // Warm exact state only, separate from locale/page-entry allocations.
   frame(lang,s,3000);
#ifdef COUNT_UI_ALLOCS
   allocation_count=0;count_allocations=true;
#endif
   auto start=std::chrono::steady_clock::now();for(unsigned k=0;k<50;k++)frame(lang,s,3000+k*33);drawMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();paints+=50;
#ifdef COUNT_UI_ALLOCS
   count_allocations=false;allocs+=allocation_count;
#endif
  }
 }
 printf("Rendered all 8 lessons in all 3 languages and staged greeting, exercised offline practice controls and true native pixels.\n");printf("Warm scene paints: %llu frames, %llu observed allocations, %.3f ms/frame host only\n",(unsigned long long)paints,(unsigned long long)allocs,drawMs/paints);guards();
#ifdef COUNT_UI_ALLOCS
 assert(allocs==0);
#endif
 printf("PASS\n");
}
