#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <vector>
#include <string>
#include "manga_translations.h"
#include "manga_type.h"
#include "visual/framebuffer_guard.h"
#include "visual/pixmap.h"
#include "visual/nocturne_v4_engine.h"
using std::string;using std::min;using std::max;
using u8=uint8_t;using u16=uint16_t;
namespace visual=m3::visual;
enum gfxScreen_t{GFX_TOP,GFX_BOTTOM};
enum{GFX_LEFT};enum{GSP_BGR8_OES,GSP_RGB565_OES};
static std::array<u8,400*240*3+32> top;
static std::array<u8,320*240*3+32> bot;
static int gfxGetScreenFormat(gfxScreen_t){return GSP_BGR8_OES;}
static bool gfxIsWide(){return false;}
static u8* gfxGetFramebuffer(gfxScreen_t s,int,u16*w,u16*h){*w=240;*h=s==GFX_TOP?400:320;return s==GFX_TOP?top.data()+16:bot.data()+16;}
#include "canvas-under-test.inc"
static uint64_t hash=1469598103934665603ull;
static void check(const uint8_t* d,size_t n){for(size_t i=0;i<n;++i){hash^=d[i];hash*=1099511628211ull;}}
static void guards(){for(int i=0;i<16;++i)assert(top[i]==0xa5&&bot[i]==0xa5&&top[top.size()-1-i]==0xa5&&bot[bot.size()-1-i]==0xa5);}
static uint32_t rng=0xdeadbeef;
static uint32_t rnd(){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static std::array<uint8_t,92*130*3> art1,art2;
template<class F>static double timed(F f){auto a=std::chrono::steady_clock::now();f();return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-a).count();}
int main(){
 top.fill(0xa5);bot.fill(0xa5);for(size_t i=0;i<art1.size();++i){art1[i]=rnd();art2[i]=rnd();}
 Canvas t(GFX_TOP),b(GFX_BOTTOM);
 const string labels[]={"Manga3DS / Nocturne","Ajustes, colección y capítulos","Привет мир Ёжик","A B C ¿Qué?"};
 // No synthetic fonts or screenshot comparison tolerances: actual
 // production bitmap glyphs and framebuffer geometry, exact pixel hashes.
 auto scene=[&](int i){
   t.rect(0,0,400,240,0x090809);b.rect(0,0,320,240,0x211a1e);
   for(int j=0;j<20;++j){int x=int(rnd()%430)-45,y=int(rnd()%270)-25,w=int(rnd()%260),h=int(rnd()%80),co=int(rnd()&0xffffff);
     t.rect(x,y,w,h,co);v4::fill(b,x,y,w,h,co,int(rnd()%256));
   }
   for(int j=0;j<25;++j){
     int x=(j%3)*130-10,y=(j/3)*27-4;
     t.type(x,y,labels[j%4],0xeae5da,j%3?ink::small:ink::large,399);
     b.type(x,y,labels[(j+i)%4],0x94142e,ink::small,319);
   }
 };
 const int iterations=240;
 auto ms=timed([&]{for(int i=0;i<iterations;++i){scene(i);if(i%13==0){check(top.data(),top.size());check(bot.data(),bot.size());}}});guards();
 printf("canvas: %d frames %.3f ms total (includes periodic framebuffer hashes)\n",iterations,ms);
 v4::Backdrop backdrop;
 auto blendMs=timed([&]{for(int i=0;i<48;++i){
   const uint8_t* image=(i&1)?art1.data():art2.data();uint64_t time=1000+i*201;
   backdrop.select(i+1,image,92,130,time,true);
   for(int f=0;f<=180;f+=30){backdrop.draw(t,time+f);check(top.data(),top.size());}
 }});
 printf("backdrop: 336 transition frames %.3f ms (includes hashes)\n",blendMs);
 using namespace m3::locale;
 std::vector<string> keys={"Inicio","Ajustes","Marcados: 44 / 114","No se pudo abrir el CBZ. Codigo 4","A fictional title without a translation","Привет!","未知のタイトル","Novedades / MangaKatana","Comprobar fuentes","Guardados",""};
 auto trMs=timed([&]{for(int i=0;i<20000;++i)for(auto&key:keys){auto v=Translate(i%2?Lang::En:Lang::Ru,key);check(reinterpret_cast<const uint8_t*>(v.data()),v.size());}});
 printf("translation: %zu lookups %.3f ms (includes hashes)\n",20000*keys.size(),trMs);
 // Every exact key, prefixed fragment and unknown byte sequence against
 // the old reference algorithm. All locales, including Spanish identity.
 for(const auto& e:kTextEntries)for(const auto&key:{string(e.es),string(e.es)+"example 123"})for(auto lang:{Lang::En,Lang::Es,Lang::Ru}){
   auto ref=key;
   if(lang!=Lang::Es){
    bool found=false;for(const auto&row:kTextEntries)if(key==row.es){ref=TextFor(lang,row);found=true;break;}
    if(!found)for(const auto&row:kTextEntries){string prefix=row.es;if(!prefix.empty()&&prefix.back()==' '&&key.compare(0,prefix.size(),prefix)==0){ref=string(TextFor(lang,row))+key.substr(prefix.size());break;}}
   }
   assert(Translate(lang,key)==ref);
 }
 guards();printf("PASS exact localization reference; framebuffer_digest=%016llx\n",(unsigned long long)hash);
}
