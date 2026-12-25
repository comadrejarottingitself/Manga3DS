// Separate non-sanitized allocation instrumentation. Production primitives
// are exercised through a fixed native-format sink; strings initialized
// before measurement. ASan/UBSan are covered by test_nocturne_v4_engine.cpp.
#include "visual/nocturne_v4_engine.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>
static bool counting=false;static size_t allocs=0;
void* operator new(size_t n) {if(counting)++allocs;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](size_t n){if(counting)++allocs;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept{std::free(p);}
void operator delete[](void* p) noexcept{std::free(p);}
struct Sink {int w=400;uint8_t pixels[400*240*3];
 uint8_t* column(int x,int y,int n){assert(x>=0&&x<w&&y>=0&&y<240&&n>0&&n<=y+1);return pixels+3*(x*240+239-y);}
 void pixel(int x,int y,int c,int a=255){assert(x>=0&&x<w&&y>=0&&y<240);auto* p=pixels+3*(x*240+239-y);for(int i=0;i<3;i++)p[i]=uint8_t(v4::mix8(p[i],(c>>(8*i))&255,a));}
 void rect(int x,int y,int width,int h,int c){for(int i=0;i<width;i++)for(int j=0;j<h;j++)pixel(x+i,y+j,c);}
};
int main(){static Sink s;static v4::Backdrop b;static v4::CoverCache<164,212> hero;static v4::CoverCache<112,144> tile;static Sink bottom;bottom.w=320;static uint8_t cover[92*130*3];const std::string lines[]={"The title is longer than SSO", "Second line also longer than SSO"};
 counting=true;
 for(int i=0;i<20;i++){
  cover[3*(46+65*92)]=uint8_t(i*13);b.draw(s,i/3,cover,92,130,i*20,true);
  hero.draw(s,cover,324,121,112,162,7,4,v4::Ivory,v4::Ink,8,8,100);
  v4::cachedBase(bottom);tile.draw(bottom,cover,45,121,72,107,-6,3,v4::Ivory,v4::Carmine,5,5,90);
  v4::rotatedText(s,15,91,lines[0],ink::logo,-5,v4::Ivory,232);
  v4::rotatedTextLines(s,15,91,lines,2,ink::logo,32,-5,v4::Ivory,232);
  v4::segmented(s,20,190,148,5,i*5);
 }
 counting=false;assert(allocs==0);std::printf("PASS: 20 composed frames including cold backdrop/text and interrupted selection: %zu heap allocations in graphic primitives\n",allocs);
}
