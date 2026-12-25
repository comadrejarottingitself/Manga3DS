#include "visual/nocturne_v4_engine.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <new>
#include <string>
#include <vector>
using namespace v4;
// Test same logical-to-column-major BGR mapping as actual Canvas. Guard
// writes at both ends, count all incoming rect/pixel coordinates; a failure
// happens before any memory write if a primitive doesn't clip correctly.
struct Sink {
 int w;std::vector<uint8_t> bytes;size_t writes=0;
 explicit Sink(int width):w(width),bytes(size_t(w)*Height*3+32,0xA7){}
 void pixel(int x,int y,int col,int a=255){
  assert(x>=0&&x<w&&y>=0&&y<Height&&a>=0&&a<=255);
  uint8_t* d=&bytes[16+3*(x*Height+Height-1-y)];
  d[0]=uint8_t(mix8(d[0],col&255,a));d[1]=uint8_t(mix8(d[1],(col>>8)&255,a));d[2]=uint8_t(mix8(d[2],(col>>16)&255,a));++writes;
 }
 void rect(int x,int y,int width,int height,int col){
  assert(x>=0&&y>=0&&width>=0&&height>=0&&x+width<=w&&y+height<=Height);
  for(int yy=y;yy<y+height;yy++)for(int xx=x;xx<x+width;xx++)pixel(xx,yy,col);
 }
 int get(int x,int y)const{
  const uint8_t* p=&bytes[16+3*(x*Height+Height-1-y)];return rgb(p[2],p[1],p[0]);
 }
 void clear(int co=0){rect(0,0,w,Height,co);writes=0;}
 bool guard()const{for(size_t i=0;i<16;++i)if(bytes[i]!=0xA7||bytes[16+size_t(w)*Height*3+i]!=0xA7)return false;return true;}
 int count(int col)const{int n=0;for(int y=0;y<Height;++y)for(int x=0;x<w;++x)n+=get(x,y)==col;return n;}
 void save(const char* path)const{
  std::ofstream out(path,std::ios::binary);out<<"P6\n"<<w<<" "<<Height<<"\n255\n";
  for(int y=0;y<Height;++y)for(int x=0;x<w;++x){int c=get(x,y);char b[]={char(c>>16),char(c>>8),char(c)};out.write(b,3);}
 }
};
static uint8_t source[92*130*3], source2[92*130*3];
static void art(){
 for(int y=0;y<130;++y)for(int x=0;x<92;++x){
  size_t i=(y*92+x)*3;
  const bool circle=(x-46)*(x-46)+(y-44)*(y-44)<25*25;
  source[i]=uint8_t(circle?225:120+x);source[i+1]=uint8_t(circle?220:70+y/2);source[i+2]=uint8_t(circle?207:90+x/3);
  source2[i]=uint8_t(230-source[i]);source2[i+1]=uint8_t(250-source[i+1]);source2[i+2]=uint8_t(240-source[i+2]);
 }
}
static void polygonTests(Sink& s){
 s.clear();const Point rect[]={{1,1},{5,1},{5,4},{1,4}};
 polygon(s,rect,0xff0000);assert(s.count(0xff0000)==12);
 const Point clipped[]={{-20,-10},{10,-10},{10,8},{-20,8}};
 polygon(s,clipped,0x123456);assert(s.count(0x123456)==80);
 const Point concave[]={{10,10},{20,10},{20,20},{15,15},{10,20}};
 polygon(s,concave,0xabcdef);assert(s.get(15,11)==0xabcdef&&s.get(15,19)!=0xabcdef);
 polygon(s,static_cast<const Point*>(nullptr),4,0);
 const int before=s.get(0,0);fill(s,-4,-4,8,8,0xffffff,128);assert(s.get(0,0)==mixColor(before,0xffffff,128));
 rotatedRect(s,5,5,24,24,7,Ivory);slant(s,s.w-3,236,20,20,4,Carmine);assert(s.guard());
}
static void imageTests(Sink& s){
 s.clear();const uint8_t solid[]={255,0,0,255,0,0,255,0,0,255,0,0};
 rotatedCover(s,solid,2,2,80,80,20,30,0,2,Ivory,Ink,0,0);
 assert(s.get(80,80)==0xff0000);assert(s.get(70,80)==Ivory);assert(s.count(0xff0000)==16*26);
 assert(s.count(Ivory)==20*30-16*26);
 rotatedCover(s,solid,2,2,130,80,20,30,7,2,Ivory,Crimson,8,8,60);
 assert(s.get(130,80)==saturate(0xff0000,60));assert(s.count(Crimson)>0);
 // Entire destination outside, edge-crossing selected tile, missing cover.
 rotatedCover(s,source,92,130,-200,80,112,162,7);
 rotatedCover(s,source,92,130,s.w-5,232,74,107,-6,2,Ivory,Crimson,5,5);
 rotatedCover(s,nullptr,0,0,4,0,74,107,-6,2,Ivory,Crimson,5,5);
 assert(s.guard());
 const Crop top=coverCrop(92,130,400,240,25,50);assert(top.wQ==92*256&&top.hQ==92*256*240/400);assert(top.yQ==(130*256-top.hQ)*25/100);
 assert(saturate(0xff0000,0)==rgb(gray709(255,0,0),gray709(255,0,0),gray709(255,0,0)));
}
struct FastSink:Sink {
 explicit FastSink(int width):Sink(width){}
 uint8_t* column(int x,int y,int n){
  assert(x>=0&&x<w&&y>=0&&y<Height&&n>0&&n<=y+1);
  return &bytes[16+3*(x*Height+Height-1-y)];
 }
};
static void cachedTests(){
 FastSink native(400);Sink reference(400);
 static CoverCache<164,212> hero;static CoverCache<112,144> tile;
 for(bool isHero:{false,true})for(int angle:{-7,-3,0,7,10})for(int cx:{-3,45,320,398})for(int cy:{5,120,239}){
  int w=isHero?112:72,h=isHero?162:107,d=isHero?8:5;
  for(int phase=0;phase<3;++phase){
   const uint8_t* ptr=phase==0?source:phase==1?source2:nullptr;
   native.clear(Panel);reference.clear(Panel);
   if(isHero)hero.draw(native,ptr,cx,cy,w,h,angle,4,Ivory,Ink,d,d,90);
   else tile.draw(native,ptr,cx,cy,w,h,angle,4,Ivory,Ink,d,d,90);
   rotatedCover(reference,ptr,92,130,cx,cy,w,h,angle,4,Ivory,Ink,d,d,90);
   assert(native.bytes==reference.bytes);
  }
 }
 // Reused pointer contents must invalidate: exact bytes compared.
 native.clear(Panel);reference.clear(Panel);
 hero.draw(native,source,324,121,112,162,7,4,Ivory,Ink,8,8,100);
 auto prior=native.bytes;const int center=3*(65*92+46);source[center]^=255;source[center+1]^=255;source[center+2]^=255;
 native.clear(Panel);hero.draw(native,source,324,121,112,162,7,4,Ivory,Ink,8,8,100);
 rotatedCover(reference,source,92,130,324,121,112,162,7,4,Ivory,Ink,8,8,100);
 assert(native.bytes==reference.bytes&&native.bytes!=prior);source[center]^=255;source[center+1]^=255;source[center+2]^=255;
 static Backdrop a,b;
 a.draw(native,1,source,92,130,1000,false);auto before=native.bytes;
 b.draw(native,2,source2,92,130,1000,false);assert(native.bytes!=before);
 a.draw(native,1000);assert(native.bytes==before);
 FastSink bottom(320);Sink slow(320);cachedBase(bottom);cachedBase(slow);
 assert(bottom.bytes==slow.bytes);bottom.clear();cachedBase(bottom);assert(bottom.bytes==slow.bytes);
 printf("Polish fixed packed caches: hero=%zu, four tiles=%zu, shared bg=288000, bottom base=230400 bytes, added total (not including 71,760 backdrop input snapshots)=%zu bytes\n",sizeof(hero),4*sizeof(tile),sizeof(hero)+4*sizeof(tile)+288000+230400);
}
static void textTests(Sink& s){
 s.clear();std::string text="Ángel Привет";
 assert(textWidth(text,ink::large)>0);
 std::string invalid="a\xf4\xff\xff\xffz";size_t pos=0;while(pos<invalid.size()){size_t old=pos;nextCodepoint(invalid,pos);assert(pos>old&&pos<=invalid.size());}
 rotatedText(s,15,91,text,ink::large,-5,Ivory,232,Ink,Carmine,-2);
 assert(s.count(Ivory)>0&&s.count(Carmine)>0);
 rotatedText(s,-20,-15,text,ink::logo,7,Ivory,80,-1,-1,0,100);
 rotatedText(s,s.w-8,231,text,ink::small,-7,Ivory,50,-1,-1);
 const std::string lines[]={"Long Russian", "Психологическая", "Title"};
 rotatedTextLines(s,15,145,lines,3,ink::large,25,-5,Ivory,232);
 assert(s.guard());
}
static void backdropTests(Sink& s){
 s.clear();Backdrop b;
 assert(Backdrop::zoneAt(400,0)==1);assert(Backdrop::zoneAt(280,0)==0);assert(Backdrop::zoneAt(100,0)==2);assert(Backdrop::zoneAt(180,220)==3);
 b.draw(s,1,source,92,130,1000,true);assert(!b.animating(1000));
 int right=s.get(360,80),left=s.get(10,80);
 assert(((right>>16)&255)>((right>>8)&255));assert(((left>>16)&255)<60); // left strong black mask
 b.draw(s,2,source2,92,130,1100,true);assert(b.animating(1100));assert(s.get(360,80)==right);
 b.draw(s,1190);assert(b.fadeProgress(1190)==127);
 int before=s.get(360,80);b.draw(s,3,source,92,130,1190,true); // interrupted at same frame
 int after=s.get(360,80);assert(absv(((before>>16)&255)-((after>>16)&255))<=2);
 b.draw(s,1400);assert(!b.animating(1400));
 assert(b.select(3,source2,92,130,1400,true)&&b.animating(1400)); // same key/modified thumbnail
 b.draw(s,4,nullptr,0,0,1401,false);int absent=s.get(360,80);b.draw(s,4,source,92,130,1402,true);assert(b.animating(1402));assert(s.get(360,80)==absent);b.draw(s,1600);assert(s.get(360,80)!=absent);
 assert(s.guard());
}
static void motionTests(Sink& s){
 Motion m;m.start(1,100,150);assert(m.active(130));assert(m.progress(100)==0);assert(m.progress(250)==Unit&&!m.active(250));
 m.start(1,200,180);assert(m.easeOut(290)>m.progress(290));m.start(2,290,90);assert(m.event()==2&&m.progress(290)==0);assert(m.progress(380)==Unit);
 m.cancel();assert(!m.active(300)&&m.progress(0)==Unit);
 s.clear();segmented(s,20,190,148,5,0);assert(s.count(Accent)==0&&s.count(MeterOff)>0);
 s.clear();segmented(s,20,190,148,5,100);assert(s.count(Accent)>0&&s.count(MeterOff)==0);
 segmented(s,-8,238,148,5,150);assert(s.guard());
}
static void composed(Sink& s,Backdrop& b,int n){
 b.draw(s,1,source,92,130,uint64_t(1000+n*16),false);
 rotatedCover(s,source,92,130,324,121,112,162,7,4,Ivory,Ink,8,8);
 rotatedText(s,15,91,"Aku no Hana",ink::logo,-5,Ivory,232,Ink,Carmine,-2);
 segmented(s,20,193,148,5,68);
}
int main(int argc,char** argv){
 art();cachedTests();Sink a(400),b(320);
 polygonTests(a);polygonTests(b);imageTests(a);imageTests(b);textTests(a);textTests(b);backdropTests(a);motionTests(a);motionTests(b);
 Backdrop bg;auto start=std::chrono::steady_clock::now();constexpr int frames=160;
 for(int i=0;i<frames;++i)composed(a,bg,i);
 const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/frames;
 printf("PASS: polygon clip, affine cover, RGBA text/shadows, CSS zones/fade interruption, segments, motion, 400/320 guard bytes; Backdrop=%zu B TextMask=%zu B; host top composite %.3f ms/frame (%d frames, not 3DS timing)\n",sizeof(Backdrop),sizeof(TextMask),ms,frames);
 if(argc>1)a.save(argv[1]);
 return 0;
}
