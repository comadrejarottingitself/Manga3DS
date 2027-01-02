#include "fb-old.h"
#include "ui/framebuffer_blit_utils.h"
namespace fbnew = framebuffer_blit_utils;
#include <vector>
#include <random>
#include <cassert>
#include <cstdio>
using namespace std;
int main(){
 mt19937 rng(3097);size_t cases=0;
 for(unsigned mode=0;mode<3;++mode)for(int panel:{320,400})for(bool preserve:{false,true})for(unsigned off=0;off<8;++off)for(int round=0;round<12;++round){
  int w=mode==2?panel:240,h=mode==2?240:panel,stride=400+(rng()%9);
  auto g0=fbold::MakeFramebufferGeometry(240,panel);auto g1=fbnew::MakeFramebufferGeometry(240,panel);
  vector<uint16_t>src((size_t)stride*h);
  for(auto &p:src)p=round%3==0?(rng()%2?0xFFFF:0):round%3==1?uint16_t(rng()):uint16_t((rng()%65536)|0x0020);
  int x0=rng()%w,y0=rng()%h,x1=min(w,x0+1+(int)(rng()%150)),y1=min(h,y0+1+(int)(rng()%120));
  if(round==0){x0=y0=0;x1=w;y1=h;}
  vector<uint8_t>a(g0.byte_size+off+32,0x93),b(a);
  fbold::ConvertLogicalRgb565RegionToPhysicalBgr888(a.data()+off,g0,src.data(),stride,x0,y0,x1,y1,mode,preserve);
  fbnew::ConvertLogicalRgb565RegionToPhysicalBgr888(b.data()+off,g1,src.data(),stride,x0,y0,x1,y1,mode,preserve);
  assert(a==b);++cases;
 }
 // Enumerate all RGB565 colors plus uneven alignments and lengths using full
 // row chunks. Include white; preserve and quantize contracts both exact.
 for(bool preserve:{false,true})for(int off=0;off<8;++off){
   vector<uint16_t> src(65536);for(size_t i=0;i<src.size();++i)src[i]=i;
   vector<uint8_t>a(65536*3+off+16,0x91),b(a);
   auto g0=fbold::MakeFramebufferGeometry(256,256);auto g1=fbnew::MakeFramebufferGeometry(256,256);
   fbold::ConvertLogicalRgb565RegionToPhysicalBgr888(a.data()+off,g0,src.data(),256,0,0,256,256,1,preserve);
   fbnew::ConvertLogicalRgb565RegionToPhysicalBgr888(b.data()+off,g1,src.data(),256,0,0,256,256,1,preserve);
   assert(a==b);++cases;
 }
 printf("PASS %zu cases, all RGB565 values, 3 orientations, alignments, partial/full spans and sentinel bytes exact\n",cases);
}
