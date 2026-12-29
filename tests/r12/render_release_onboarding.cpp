#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <string>
#include <map>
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
namespace m3 {
static bool languageReady=false,contentReady=false,localeReady=false,stop=false;
static Lang contentLanguage=Lang::En;static map<string,List> disk;static string out,tag;static int wantedUi=0,wantedContent=0;
static void setUiLang(Lang lang){uiLang=lang;}
static List load(const string&name){auto i=disk.find(name);return i==disk.end()?List{}:i->second;}
static bool save(const string&name,const List&v){disk[name]=v;return true;}
static string path(const string&key){return key;}
static bool fileExists(const string&p){return disk.count(p)>0;}
static void notice(const string&){assert(false&&"unexpected onboarding error");}
static int pick(string title,const List&items,int&pos,string tip){
 bool ui=title=="Idioma / Language / Язык";pos=ui?wantedUi:wantedContent;assert(pos>=0&&pos<int(items.size()));
 // Actual pick/display code's localized selected detail and same native
 // two-screen dialog primitives; input choice scripted for capture only.
 Canvas t(GFX_TOP),b(GFX_BOTTOM);nvDialogTop(t,tr(title),tr(items[pos]),tr(tip),-1,false);nvDialogBottom(b,tr(title),items,pos,tr(items[pos]),t.ready());capture(out,tag+(ui?"_01_ui":"_04_content"));return pos;
}
static int nvTourPage(Lang lang,bool greeting,int step=0,bool required=false){
 assert(required);ITour::State s(greeting,step,required);Canvas t(GFX_TOP),b(GFX_BOTTOM);
 if(greeting){nvTutorialDraw(t,b,lang,s,800);capture(out,tag+"_02_prologue");s.stage=1;s.pageAt=0;nvTutorialDraw(t,b,lang,s,2500);capture(out,tag+"_03_welcome");return 1;}
 nvTutorialDraw(t,b,lang,s,1200);capture(out,tag+"_lesson_"+to_string(step));
 if(step==ITour::ReadModes){for(int mode=0;mode<4;mode++){s.focus=mode;nvTutorialDraw(t,b,lang,s,2400);capture(out,tag+"_mode_"+to_string(mode));}}
 if(lang==Lang::It&&step==ITour::Download){s.multi=true;nvTutorialDraw(t,b,lang,s,2200);capture(out,tag+"_lesson_multi");}
 return 1;
}
#include "manga_onboarding_flow.inc"
}
int main(int argc,char**argv){using namespace m3;assert(argc==2);out=argv[1];top.fill(0xa5);bottom.fill(0xa5);bottomConsole=false;
 for(int l=0;l<6;l++){disk.clear();languageReady=contentReady=localeReady=stop=false;uiLang=Lang::Es;contentLanguage=Lang::En;wantedUi=l;wantedContent=l%3;tag=locale::Code(locale::AvailableUiLanguages()[l]);initLocale();assert(localeReady&&load("nocturneTutorial")==List({"2","complete"}));}
 puts("PASS actual startup flow with native selector/prologue/content captures in ES/EN/RU/FR/PT-BR/IT (mandatory all lessons, no online calls)");}
