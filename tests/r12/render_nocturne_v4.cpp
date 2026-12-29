#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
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
#include "visual/hero_cover.h"
#include "visual/icons.h"
#include "visual/tutorial.h"
#include "visual/animation.h"
#include "visual/nocturne_candidate_clipset_old.h"
#include "visual/nocturne_original_art.h"
#include "shared/multidownload_utils.h"
#include "app/version.h"
#ifdef COUNT_UI_ALLOCS
#include "../allocation_counter.h"
#endif
using u8=uint8_t;using u16=uint16_t;using u64=uint64_t;
enum gfxScreen_t{GFX_TOP,GFX_BOTTOM};enum{GFX_LEFT};enum{GSP_BGR8_OES,GSP_RGB565_OES};
static std::array<u8,400*240*3+32> top;
static std::array<u8,320*240*3+32> bottom;
// Hardware osGetTime is a live clock. Keep mock clock loads observable
// under ASan/O1 too; otherwise identical inlined nvNow() expressions
// were commoned across scripted mock time assignments.
static volatile u64 fakeNow=1000;
static bool bottomConsole=true,wideMode=false;
static u64 osGetTime(){return fakeNow;}
static int gfxGetScreenFormat(gfxScreen_t s){return s==GFX_BOTTOM&&bottomConsole?GSP_RGB565_OES:GSP_BGR8_OES;}
static bool gfxIsWide(){return wideMode;}
static u8* gfxGetFramebuffer(gfxScreen_t s,int,u16*w,u16*h){if(w)*w=240;if(h)*h=s==GFX_TOP?(wideMode?800:400):320;return s==GFX_TOP?top.data()+16:bottom.data()+16;}
static bool aptMainLoop(){return true;}
static void hidScanInput(){}
static int hidKeysDown(){return 1;}
static void gfxFlushBuffers(){}
static void gfxSwapBuffers(){}
static void gspWaitForVBlank(){}
namespace m3 {
using namespace std;
using List=vector<string>;using Pixels=vector<uint8_t>;using locale::Lang;
static Lang uiLang=Lang::Es;
static string tr(const string&s){return locale::Translate(uiLang,s);}
#include "manga_canvas.inc"
#include "manga_nocturne_common.inc"
#include "manga_nocturne_dialog.inc"
struct Progress12 {string file;int page,count;Progress12(string f,int p,int c):file(f),page(p),count(c){} };
static map<string,Pixels> thumb;
static hero_cover::State heroCover;
static map<string,string> synopsis;
static List visible;
static map<string,string> testOwners;
static string owner(string s){auto i=testOwners.find(s);return i==testOwners.end()?s:i->second;}
static void cacheRead(string){}
static const Pixels& artFor(const string&u){static const Pixels empty;auto i=thumb.find(u);return i==thumb.end()?empty:i->second;}
static string titleOf(string s){return s;}
#ifdef TEST_PAINT_ALTERNATE
static string fixtureAlternate;
static unsigned fixtureAlternateCalls=0;
static string reliableAlternateFor(string){++fixtureAlternateCalls;return fixtureAlternate;}
#else
static string reliableAlternateFor(string){return "";}
#endif
static bool startsWith(const string&s,const string&p){return s.rfind(p,0)==0;}
static string idof(string s){uint32_t h=2166136261u;for(unsigned char c:s)h=(h^c)*16777619u;return to_string(h);}
static pair<string,Progress12> progress={"CAP. 24 / 68%",{"fixture",67,100}};
static const pair<string,Progress12>& label12(const string&){return progress;}
int tab=0;
List tabs={"Inicio","Buscar","Historial","SD","Ajustes"};
#include "manga_nocturne_menu.inc"
#include "manga_nocturne_chapters.inc"
#include "manga_nocturne_download.inc"
}
static void guards(){
 for(int i=0;i<16;i++){assert(top[i]==0xa5&&bottom[i]==0xa5);assert(top[top.size()-1-i]==0xa5&&bottom[bottom.size()-1-i]==0xa5);}
}
static void save(const std::string& path,gfxScreen_t s){
 auto p=gfxGetFramebuffer(s,0,nullptr,nullptr);int w=s==GFX_TOP?400:320;
 std::ofstream f(path,std::ios::binary);f<<"P6\n"<<w<<" 240\n255\n";
 for(int y=0;y<240;y++)for(int x=0;x<w;x++){const u8*d=p+3*(x*240+239-y);f.put(d[2]);f.put(d[1]);f.put(d[0]);}assert(f.good());
}
static void capture(const std::string&out,const std::string&name){
 guards();save(out+"/"+name+"_top.ppm",GFX_TOP);save(out+"/"+name+"_bottom.ppm",GFX_BOTTOM);
}
int main(int argc,char**argv){
 assert(argc==3||argc==4);using namespace m3;nvMotionMode=1;
 if(argc==4)assert(nocturne_theme::Set(atoi(argv[3])));
 const string out=argv[1];
 top.fill(0xa5);bottom.fill(0xa5);
 nvBootFrame(0);guards();save(out+"/00_boot_0_top.ppm",GFX_TOP);
 nvBootFrame(128);guards();save(out+"/00_boot_128_top.ppm",GFX_TOP);
 nvBootFrame(256);guards();save(out+"/00_boot_256_top.ppm",GFX_TOP);
 // Wrong-format console stays byte-identical across full boot.
 assert(std::all_of(bottom.begin(),bottom.end(),[](u8 v){return v==0xa5;}));
 Canvas rejected(GFX_BOTTOM);assert(!rejected.ready());rejected.rect(0,0,320,240,0);
 assert(std::all_of(bottom.begin(),bottom.end(),[](u8 v){return v==0xa5;}));bottomConsole=false;
 // Identical synthetic artwork to the actual browser reference, not live data.
 std::ifstream f(argv[2],std::ios::binary);Pixels fixture((std::istreambuf_iterator<char>(f)),{});assert(fixture.size()==92*130*3);
 const List urls={"https://www.leercapitulo.co/manga/aku","https://www.leercapitulo.co/manga/chainsaw","https://www.leercapitulo.co/manga/nana","https://www.leercapitulo.co/manga/berserk"};
 const List titles={"Aku no Hana","Chainsaw Man","NANA","Berserk"};
 for(size_t i=0;i<urls.size();i++){thumb[urls[i]]=fixture;nvStoreMeta(urls[i],titles[i],i==0?"Shuzo Oshimi":"");}
 const List heads={"Seguir leyendo","Guardados","Explorar"};
 const List cfg={"Idioma / Language","Idioma del contenido / Content language","Modo de lectura / Normal","Comprobar fuentes","Controles personalizados"};
 auto mainFrame=[&](int t,const List&v,int p,const List&h,int shelf,const string&note,const string&action,const string&hint,bool pending=false){
  tab=t;nvBeginVisible();info(t==4?nvLastHero:v.empty()?"":v[p],note,hint,action);Canvas b(GFX_BOTTOM);nvDrawMain(b,v,p,0,h,shelf,pending,t==1?"Aku no Hana":"",tr(hint));nvFinishVisible();
 };
 mainFrame(0,urls,0,heads,0,"Seguir leyendo","A Continuar","A Abrir   X Guardar   L/R Pestanas");
 auto rgbat=[](const u8*base,int x,int y){const u8*d=base+3*(x*240+239-y);return (d[2]<<16)|(d[1]<<8)|d[0];};
 assert(rgbat(bottom.data()+16,200,4)==nvCar());
 assert(rgbat(bottom.data()+16,52,226)==nvIvory || rgbat(bottom.data()+16,9,230)==nvIvory);
 capture(out,"01_home");
 // Native card pixels must stay in the exact matching touch region, for
 // first and last slots, every content tab and every transition phase.
 auto rgbvalue=[](int x,int y){const u8* d=bottom.data()+16+3*(x*240+239-y);return (d[2]<<16)|(d[1]<<8)|d[0];};
 for(int t=0;t<=3;t++)for(int slot:{0,3})for(auto fx:{V4Fx::None,V4Fx::Focus,V4Fx::Tab})for(int phase:{0,25,50,100}){
  tab=t;fakeNow+=500;nvFocus.update(t,0,slot==0?3:0,nvNow());fakeNow+=200;nvFocus.update(t,0,slot,nvNow());
  nvStart(fx);fakeNow+=v4Duration(fx)*phase/100;Canvas b(GFX_BOTTOM);
  constexpr int mark=0x12f3a5;b.rect(0,0,320,240,mark);
  nvCard(b,urls[slot],45+slot*76,121,68,100,-6,true,slot,true,slot);
  int changed=0;
  for(int y=0;y<240;y++)for(int x=0;x<320;x++)if(rgbvalue(x,y)!=mark){
   ++changed;assert(V4Layout::gridAt(x,y)==slot);
   assert(!V4Layout::deleteAt(x,y)&&nvFilterHit(heads,x,y)==-1&&!(y>=42&&y<66)&&V4Layout::navAt(x,y)==-1);
  }
  assert(changed>3000);assert(V4Layout::gridAt(V4Layout::GridX+slot*V4Layout::GridStep,V4Layout::GridY)==slot);
  assert(V4Layout::gridAt(V4Layout::GridX+(slot+1)*V4Layout::GridStep-1,V4Layout::GridEnd-1)==slot);
  assert(V4Layout::gridAt(V4Layout::GridX+slot*V4Layout::GridStep,V4Layout::GridY-1)==-1);
  assert(V4Layout::gridAt(V4Layout::GridX+slot*V4Layout::GridStep,V4Layout::GridEnd)==-1);guards();
 }
 // Detail pattern from native 144x200 source, with the low card derived
 // from the same source by area average (not enlarged from 92x130).
 Pixels original=thumb[urls[0]],hi(hero_cover::Bytes),low(92*130*3);
 for(int y=0;y<hero_cover::Height;y++)for(int x=0;x<hero_cover::Width;x++){
  int v=((x/2+y/2)%2)?226:20;for(int z=0;z<3;z++)hi[(y*hero_cover::Width+x)*3+z]=uint8_t(v);
 }
 for(int y=0;y<130;y++)for(int x=0;x<92;x++)for(int z=0;z<3;z++){
  int sum=0,n=0;
  for(int yy=y*200/130;yy<max(y*200/130+1,(y+1)*200/130);yy++)for(int xx=x*144/92;xx<max(x*144/92+1,(x+1)*144/92);xx++){sum+=hi[(yy*144+xx)*3+z];++n;}
  low[(y*92+x)*3+z]=uint8_t(sum/n);
 }
 v4anim.fx=V4Fx::None;thumb[urls[0]]=low;fakeNow+=1000;
 mainFrame(0,urls,0,heads,0,"Seguir leyendo","A Continuar","A Abrir");auto lowTop=top;auto lowBottom=bottom;
 capture(out,"identity_hero_low");assert(heroCover.publish(urls[0],hi));
 mainFrame(0,urls,0,heads,0,"Seguir leyendo","A Continuar","A Abrir");
 assert(top!=lowTop&&bottom==lowBottom);capture(out,"identity_hero_high");
 heroCover=hero_cover::State{};thumb[urls[0]]=original;fakeNow+=1000;
 mainFrame(0,urls,0,heads,0,"Seguir leyendo","A Continuar","A Abrir");fakeNow+=250;
 mainFrame(0,urls,0,heads,0,"Seguir leyendo","A Continuar","A Abrir");

 mainFrame(1,urls,0,heads,0,"Resultados","A Abrir","X Buscar   A Abrir   L/R Pestanas");capture(out,"02_search");
 mainFrame(2,urls,0,heads,0,"Historial","A Continuar","A Continuar   Y Capitulos   B Atras");capture(out,"03_history");
 testOwners["Aku no Hana - 24 L-ab123456.cbz"]=urls[0];testOwners["Berserk - 37 L-bb123456.cbz"]=urls[3];
 mainFrame(3,{"Aku no Hana - 24 L-ab123456.cbz","Berserk - 37 L-bb123456.cbz"},0,heads,0,"Descargas","A Abrir","Y Eliminar   A Abrir   L/R Pestanas");capture(out,"04_sd");
 const string remembered=nvLastHero;
 mainFrame(4,cfg,0,heads,0,cfg[0],"A Cambiar","A Cambiar   B Inicio   START Salir");
 assert(nvLastHero==remembered&&nvHeroTitle.last=="Idioma");
 capture(out,"05_settings");
 mainFrame(4,cfg,4,heads,0,cfg[4],"A Cambiar","A Cambiar   B Inicio   START Salir");
 assert(nvLastHero==remembered&&nvHeroTitle.last==cfg[4]);capture(out,"05b_settings_controls");
 List chapters;for(int i=1;i<=53;i++)chapters.push_back(to_string(i));
 auto downloaded=[](int i){return i==0||i==2;};
 multidownload::Selection sel;sel.Reset(chapters.size());sel.SelectRange(1,4);
 tab=0;info(urls[0],"Cap. 5","SELECT Cambiar fuente","A Leer");
 {Canvas b(GFX_BOTTOM);nvChapterPanel(b,titles[0],"LeerCapitulo","InManga",chapters,4,false,true,sel,downloaded);}
 capture(out,"06_chapters");
 {Canvas b(GFX_BOTTOM);nvChapterPanel(b,titles[0],"LeerCapitulo","InManga",chapters,4,true,true,sel,downloaded);}
 capture(out,"06b_multiselect");
 {Canvas t(GFX_TOP),b(GFX_BOTTOM);bool hero=nvRenderTransferHero(urls[0],1,3,14);nvDownloadPanel(t,b,"Aku no Hana",9,21,731,1,3,0,3,0,43,14,"",hero);}
 capture(out,"07_download");
 {Canvas t(GFX_TOP),b(GFX_BOTTOM);nvStart(V4Fx::Complete);if(!nvRenderNoticeHero(tr("Descarga completada")))nvDialogTop(t,tr("Descarga completada"),tr("Cola completada."),"A / B Volver",-1);nvDialogBottom(b,tr("Descarga completada"),{"Volver"},0,tr("Cola completada."),true);}
 capture(out,"08_download_complete");
 {Canvas t(GFX_TOP),b(GFX_BOTTOM);nvStart(V4Fx::Confirm);nvDialogTop(t,tr("Confirmar"),"Aku no Hana / 2 capitulos","A Elegir",-1);nvDialogBottom(b,tr("Confirmar"),{"Cancelar","Eliminar"},0,"Aku no Hana",true);}
 capture(out,"09_confirm");
 {Canvas t(GFX_TOP),b(GFX_BOTTOM);nvStart(V4Fx::Error);nvDialogTop(t,"Error","No se pudieron eliminar algunos archivos.","A / B Volver",-1);nvDialogBottom(b,"Error",{"Volver"},0,"No se pudieron eliminar algunos archivos.",true);}
 capture(out,"10_error");
 {Canvas t(GFX_TOP),b(GFX_BOTTOM);nvDialogTop(t,"Idioma / Language","Español / English / Русский","A OK",-1);nvDialogBottom(b,"Idioma / Language",{"Español","English","Русский"},0,"",true);}
 capture(out,"11_language");
 for(Lang lang:{Lang::Es,Lang::En,Lang::Ru}){
  string tag=lang==Lang::Es?"es":lang==Lang::En?"en":"ru";uiLang=lang;fakeNow+=500;
  {Canvas t(GFX_TOP),b(GFX_BOTTOM);nvTutorialDraw(t,b,lang,true,0,0,60);}capture(out,"12_welcome_appear_"+tag);
  {Canvas t(GFX_TOP),b(GFX_BOTTOM);nvTutorialDraw(t,b,lang,true,0,0,400);}capture(out,"12_welcome_"+tag);
  {Canvas t(GFX_TOP),b(GFX_BOTTOM);nvDialogTop(t,tr("Idioma del contenido / Content language"),tr("A  OK"),"A OK",-1);nvDialogBottom(b,tr("Idioma del contenido / Content language"),{"Espanol (LeerCapitulo, InManga)","English (MangaKatana, MangaPill)","Ruso (ReManga, MangaLib)"},0,"",true);}capture(out,"13_content_language_"+tag);
  for(int step=0;step<4;step++){{Canvas t(GFX_TOP),b(GFX_BOTTOM);nvTutorialDraw(t,b,lang,false,step,step%3,800);}capture(out,"14_tour_"+tag+"_"+to_string(step+1));}
  nvStoreMeta(urls[0],lang==Lang::Ru?"Очень длинное название психологической манги в двух строках":"The Very Long Psychological Manga Title for Layout Stress", "");mainFrame(0,urls,0,heads,0,"Seguir leyendo","A Continuar","A Abrir  X Guardar  L/R Pestanas");capture(out,"15_long_title_"+tag);
 }
 uiLang=Lang::Es;nvStoreMeta(urls[0],titles[0],"Shuzo Oshimi");
 // More real states; history/favorites/explore filters use actual application
 // menu rendering, and source/diagnostics use the exact reusable dialogs.
 mainFrame(0,{urls[2],urls[3]},0,heads,1,"Guardados","A Abrir","A Abrir  L/R Pestanas");capture(out,"16_favorites");
 mainFrame(0,{"Buscar manga"},0,heads,2,"Explorar","X Buscar manga","X Buscar  L/R Pestanas");capture(out,"17_explore");
 mainFrame(1,{},0,heads,0,"Resultados","X Buscar manga","B Cancelar",true);capture(out,"18_search_loading");
 for(auto pair:{make_pair("19_source_selector",List{"Automatica","LeerCapitulo","InManga"}),make_pair("20_reading_modes",List{"Normal","Horizontal","Modo libro","Doble pantalla"}),make_pair("21_sd_delete_options",List{"Cancelar","Eliminar capitulo","Eliminar serie"}),make_pair("22_diagnostics",List{"LeerCapitulo: OK","InManga: OK","Volver"})}){
  Canvas t(GFX_TOP),b(GFX_BOTTOM);nvDialogTop(t,tr(pair.first=="19_source_selector"?"Fuente / Source":pair.first=="20_reading_modes"?"Modo de lectura":pair.first=="21_sd_delete_options"?"Eliminar descarga":"Comprobar fuentes"),"Aku no Hana","A Elegir",-1);nvDialogBottom(b,tr(pair.first=="19_source_selector"?"Fuente / Source":pair.first=="20_reading_modes"?"Modo de lectura":pair.first=="21_sd_delete_options"?"Eliminar descarga":"Comprobar fuentes"),pair.second,0,"Aku no Hana",true);capture(out,pair.first);
 }
 // Background fade uses distinct synthetic brightness variants, not different
 // copyrighted covers. Main reference screenshots above use identical fixture.
 for(auto &c:thumb[urls[1]])c=(uint8_t)(c/2+40);
 // Actual UI functions for each transition, 4 captured time instants.
 for(V4Fx fx:{V4Fx::Tab,V4Fx::Focus,V4Fx::Back,V4Fx::Favorite,V4Fx::Error,V4Fx::Confirm,V4Fx::Download,V4Fx::Complete,V4Fx::Mark,V4Fx::Detail,V4Fx::Chapter,V4Fx::Loading}){
  fakeNow+=1000;mainFrame(0,urls,0,heads,0,"Seguir leyendo","A Continuar","A Abrir  X Guardar  L/R Pestanas");nvStart(fx);auto began=fakeNow;
  for(int pct:{0,25,50,100}){
   fakeNow=began+v4Duration(fx)*pct/100;
   if(fx==V4Fx::Tab||fx==V4Fx::Focus||fx==V4Fx::Back){
    mainFrame(fx==V4Fx::Tab?1:0,urls,fx==V4Fx::Focus?1:0,heads,0,"Seguir leyendo","A Continuar","A Abrir  X Guardar  L/R Pestanas");
   }else if(fx==V4Fx::Detail||fx==V4Fx::Chapter||fx==V4Fx::Mark){
    info(urls[0],"Cap. 5","SELECT Cambiar fuente","A Leer");
    Canvas b(GFX_BOTTOM);nvChapterPanel(b,titles[0],"LeerCapitulo","InManga",chapters,4,fx==V4Fx::Mark,true,sel,downloaded);
   }else if(fx==V4Fx::Download){
    Canvas t(GFX_TOP),b(GFX_BOTTOM);bool hero=nvRenderTransferHero(urls[0],1,3,14);nvDownloadPanel(t,b,"Aku no Hana",9,21,731,1,3,0,3,0,43,14,"",hero);
   }else{
    Canvas t(GFX_TOP),b(GFX_BOTTOM);
    bool confirm=fx==V4Fx::Confirm, loading=fx==V4Fx::Loading;
    string title=fx==V4Fx::Error?"Error":confirm?"Confirmar":loading?"Abriendo":"Manga3DS";
    string msg=fx==V4Fx::Favorite?"Serie guardada":fx==V4Fx::Complete?"Cola completada.":fx==V4Fx::Error?"No se pudo abrir el capítulo.":confirm?"Eliminar capítulo":"Cargando";
    nvDialogTop(t,tr(title),tr(msg),"A / B Volver",-1,loading);
    List items=loading?List{}:confirm?List{"Cancelar","Eliminar"}:List{"Volver"};
    nvDialogBottom(b,tr(title),items,0,tr(msg),true);
   }
   capture(out,"motion_"+to_string((int)fx)+"_"+to_string(pct));
  }
 }
 // Continuous focus interruption: reverse before 170 ms expires, and
 // verify neither card's in-flight amount jumps. Tab invalidates slots
 // immediately, then settles on exact current selection, not the old one.
 fakeNow+=1000;v4anim.fx=V4Fx::None;
 mainFrame(0,urls,0,heads,0,"Seguir leyendo","A Continuar","A Abrir");
 fakeNow+=200;mainFrame(0,urls,0,heads,0,"Seguir leyendo","A Continuar","A Abrir");
 nvStart(V4Fx::Focus);mainFrame(0,urls,1,heads,0,"Seguir leyendo","A Continuar","A Abrir");
 fakeNow+=42;int active=nvFocus.amount(1,nvNow()),old=nvFocus.amount(0,nvNow());
 assert(active>0&&active<256&&old>0&&old<256);
 nvStart(V4Fx::Focus);mainFrame(0,urls,0,heads,0,"Seguir leyendo","A Continuar","A Abrir");
 assert(nvFocus.amount(1,nvNow())==active&&nvFocus.amount(0,nvNow())==old);
 capture(out,"rapid_focus_reverse");
 fakeNow+=25;nvStart(V4Fx::Tab);mainFrame(1,urls,2,heads,0,"Resultados","A Abrir","A Abrir");
 assert(nvFocus.amount(2,nvNow())==256);
 fakeNow+=25;nvStart(V4Fx::Tab);mainFrame(2,urls,3,heads,0,"Historial","A Continuar","A Continuar");
 assert(nvFocus.amount(3,nvNow())==256);
 fakeNow+=250;nvFrame();assert(v4anim.fx==V4Fx::None);
 mainFrame(2,urls,3,heads,0,"Historial","A Continuar","A Continuar");
 auto settledBottom=bottom;capture(out,"rapid_tabs_settled");fakeNow+=100;
 mainFrame(2,urls,3,heads,0,"Historial","A Continuar","A Continuar");
 assert(bottom==settledBottom);
 // Return path from 800-column reader: no write to wide top; reason bottom visible.
 wideMode=true;auto topBefore=top;
 {Canvas t(GFX_TOP),b(GFX_BOTTOM);assert(!t.ready());nvDialogBottom(b,"Error",{"Volver"},0,"Primer o último capítulo",false);}
 assert(top==topBefore);save(out+"/16_wide_notice_bottom.ppm",GFX_BOTTOM);wideMode=false;
 // Every hit region is finite, uses visible laid-out slots.
 for(int i=0;i<5;i++)assert(V4Layout::navAt(34+i*62,210)==i);
 assert(V4Layout::navAt(30,202)==-1&&V4Layout::gridAt(45,69)==-1&&V4Layout::gridAt(45,184)==-1);
 assert(nvFilterHit(heads,12,48)==0&&nvFilterHit(heads,10+nvFilterWidth(heads,0)+nvFilterWidth(heads,1)+2,48)==2);
 assert(V4Layout::deleteAt(12,42)&&!V4Layout::deleteAt(12,203));
 assert(nvFileChapter("Aku no Hana - 24 L-ab123456.cbz")=="24" && nvFileChapter("random.cbz").empty());
 assert(V4Layout::listAt(173,false)==2&&V4Layout::listAt(174,false)==-1);
 // No representation of physical FPS: timings are host render harness only.
 v4anim.fx=V4Fx::None;mainFrame(0,urls,0,heads,0,"Seguir leyendo","A Continuar","A Abrir  X Guardar  L/R Pestanas");
 auto start=std::chrono::steady_clock::now();
#ifdef COUNT_UI_ALLOCS
 allocation_count=0;count_allocations=true;
#endif
 for(int i=0;i<30;i++){fakeNow+=33;mainFrame(0,urls,0,heads,0,"Seguir leyendo","A Continuar","A Abrir  X Guardar  L/R Pestanas");}
#ifdef COUNT_UI_ALLOCS
 count_allocations=false;printf("Full native menu host allocations per frame: %.2f (includes legacy-style metadata strings/test fixture and visible URL list)\n",allocation_count/30.0);
#endif
 auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
 printf("Full top+bottom host render %.3f ms/frame; no real-console timing claim.\n",elapsed/30);
 // Distinct selected manga + transient focus (cold cover pose/cache
 // and background phase), versus unchanged steady render above.
 double sum=0,worst=0;for(int i=0;i<32;++i){
  fakeNow+=26;nvStart(V4Fx::Focus);
  int selected=(i+1)%4;auto t0=std::chrono::steady_clock::now();
  mainFrame(0,urls,selected,heads,0,"Seguir leyendo","A Continuar","A Abrir  X Guardar  L/R Pestanas");
  fakeNow+=25;mainFrame(0,urls,selected,heads,0,"Seguir leyendo","A Continuar","A Abrir  X Guardar  L/R Pestanas");
  double dt=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count()/2;
  sum+=dt;worst=std::max(worst,dt);
 }
 printf("Full native cold focus/animated pair mean %.3f ms/frame; max pair mean %.3f ms/frame (64 frames)\n",sum/32,worst);
 printf("Native added caches %zu bytes (tiles + hero + shared bg + base + two exact thumb snapshots; pre-existing backdrop LUT/gray not included)\n",sizeof(nvTileCache)+sizeof(nvHeroCache)+288000+230400+71760);
 // New picker and settings row, all three current UI locales.
 for(Lang lang:{Lang::Es,Lang::En,Lang::Ru,Lang::Fr,Lang::PtBr,Lang::It}){
  uiLang=lang;const string tag=locale::Code(lang);
  List themes;for(int i=0;i<nocturne_theme::Count;++i)themes.push_back(tr(nocturne_theme::Label(i)));
  List themeCfg={tr("Animaciones"),tr("Tema")+" / "+themes[nocturne_theme::Current()],tr("Controles personalizados")};
  mainFrame(4,themeCfg,1,heads,0,themeCfg[1],"A Cambiar","A Cambiar   B Inicio   START Salir");capture(out,"theme_settings_"+tag);
  {Canvas t(GFX_TOP),b(GFX_BOTTOM);nvDialogTop(t,tr("Tema"),"",tr("A  Elegir    B  Atras"),-1);nvDialogBottom(b,tr("Tema"),themes,nocturne_theme::Current(),"",true);}
  capture(out,"theme_picker_"+tag);
 }
 // Native Italian main navigation using the same actual source-label,
 // metadata and row functions; all covers remain the synthetic fixture.
 uiLang=Lang::It;tab=0;fakeNow+=1000;
 mainFrame(0,urls,0,heads,0,"Seguir leyendo",tr("A Continuar"),"A Continuar   Y Capitulos   B Atras");capture(out,"it_home");
 mainFrame(4,{tr("Controles personalizados"),tr("Modo de lectura"),tr("Tema")+" / "+tr("Azul")},0,heads,0,tr("Controles personalizados"),"A Cambiar","A Cambiar   B Inicio   START Salir");capture(out,"it_settings");
#ifdef TEST_PAINT_ALTERNATE
 // Native framebuffer equality with an actual positive source label and
 // empty result. The synthetic fixture uses identical clock/animation state.
 uiLang=Lang::Es;tab=0;v4anim.fx=V4Fx::None;fakeNow+=1000;
 fixtureAlternate="https://inmanga.com/ver/manga/fixture/title";
 info(urls[0],"Seguir leyendo","A Continuar","A Abrir");fakeNow+=1000;
 info(urls[0],"Seguir leyendo","A Continuar","A Abrir");
 auto liveTop=top;
 PaintAlternateMemo paintMemo;fixtureAlternateCalls=0;
 info(urls[0],"Seguir leyendo","A Continuar","A Abrir","",-1,&paintMemo);
 assert(top==liveTop&&fixtureAlternateCalls==1);
 info(urls[0],"Seguir leyendo","A Continuar","A Abrir","",-1,&paintMemo);
 assert(top==liveTop&&fixtureAlternateCalls==1);
 fixtureAlternate="";paintMemo.Clear();
 info(urls[0],"Seguir leyendo","A Continuar","A Abrir");
 auto liveNegative=top;
 assert(liveNegative!=liveTop);
 info(urls[0],"Seguir leyendo","A Continuar","A Abrir","",-1,&paintMemo);
 assert(top==liveNegative);
 puts("PASS paint alternate source-label native framebuffer equality");
#endif
 guards();printf("PASS: native screens/render guards, wrong-format boot, wide notice, touch geometry, 12 event sequences, localized fixtures\n");
}
