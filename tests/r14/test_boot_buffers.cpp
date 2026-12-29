#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include "manga_translations.h"
#include "manga_type.h"
#include "visual/framebuffer_guard.h"
#include "visual/nocturne_reference_fonts.h"
#include "visual/nocturne_v4_engine.h"
#include "visual/icons.h"
#include "visual/animation.h"
#include "visual/nocturne_candidate_clipset_old.h"
#include "visual/nocturne_original_art.h"
using u8=uint8_t;using u16=uint16_t;using u64=uint64_t;
enum gfxScreen_t{GFX_TOP,GFX_BOTTOM};enum{GFX_LEFT};enum{GSP_BGR8_OES,GSP_RGB565_OES};
static std::array<u8,400*240*3+32> top[2];
static std::array<u8,320*240*3+32> bottom;
static u64 fakeNow=1000;
static int back=0,swaps=0;
static bool pending=false,skip=false;
static u64 osGetTime(){return fakeNow;}
static int gfxGetScreenFormat(gfxScreen_t s){return s==GFX_BOTTOM?GSP_RGB565_OES:GSP_BGR8_OES;}
static bool gfxIsWide(){return false;}
static u8* gfxGetFramebuffer(gfxScreen_t s,int,u16*w,u16*h){assert(!pending);*w=240;*h=s==GFX_TOP?400:320;return s==GFX_TOP?top[back].data()+16:bottom.data()+16;}
static bool aptMainLoop(){return true;}
static void hidScanInput(){}
static int hidKeysDown(){return skip?1:0;}
static void gfxFlushBuffers(){}
static void gfxSwapBuffers(){assert(!pending);back^=1;pending=true;++swaps;}
static void gspWaitForVBlank(){pending=false;fakeNow+=17;}
namespace m3 {
using namespace std;using List=vector<string>;using locale::Lang;
static string tr(const string&s){return s;}
#include "manga_canvas.inc"
#include "manga_nocturne_common.inc"
}
int main(){
 using namespace m3;
 for(int mode=0;mode<=3;++mode)for(bool modern:{false,true})for(bool key:{false,true}){
  top[0].fill(0xa5);top[1].fill(0xa5);bottom.fill(0x5a);
  nvMotionMode=mode;nvMotionModern=modern;skip=key;fakeNow=1000;back=0;swaps=0;pending=false;
  nvBoot();
  assert(swaps>=2&&!pending);
  assert(top[0]==top[1]); // Both buffers must retain the final artwork.
  assert(top[0][16]!=0xa5); // Artwork actually drawn.
  assert(std::all_of(bottom.begin(),bottom.end(),[](u8 b){return b==0x5a;}));
  for(auto &t:top)for(int i=0;i<16;++i)assert(t[i]==0xa5&&t[t.size()-1-i]==0xa5);
 }
 printf("PASS: all motion profiles, Old/New, skip/no skip, both final splash buffers, canaries and console preserved\n");
}
