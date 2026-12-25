#include "formats/common/fixed_layout_blit_utils.h"
#include "manga_motion.h"
#include "manga_reader_options.h"
#include <cassert>
#include <cstdio>
#include <random>
namespace reference {
void BlitRgb565SurfaceScaledCrop(u16*,int,int,int,int,int,int,int,const u16*,size_t,int,int,int,int,int,int,bool,int,int,int,int,int);
}
int main(){
  manga_reader::Motion m;
  for(unsigned i=1;i<=100;++i)m.record(i*1000,i*1000+3,i*1000+6,i*1000+6-i);
  assert(m.intervals.percentile(95)==95 && m.intervals.percentile(50)==50 && m.slow==50);
  m.record(200000,200002,200990,0);
  assert(m.first.peak==990 && m.intervals.n==100 && m.present.peak==988);
  manga_reader::Options opt; opt.quietUntil=520;assert(opt.postpone(400)&&!opt.postpone(520)&&!opt.postpone(10));
  std::mt19937 rng(512);
  size_t checked=0;
  for(int n=0;n<240;++n){
    int w=1+rng()%480,h=1+rng()%480,dw=1+rng()%800,dh=1+rng()%440;
    int x=-int(rng()%13),y=-int(rng()%15),cx=rng()%w,cy=rng()%h;
    std::vector<u16> pixels(w*h),a(dw*dh,1234),b(a);
    for(auto &v:pixels)v=rng();
    auto run=[&](decltype(&reference::BlitRgb565SurfaceScaledCrop) fn,std::vector<u16>& dst){
      fn(dst.data(),dw,dw,dh,x,y,dw,dh,pixels.data(),pixels.size(),w,h,cx,cy,w-cx,h-cy,true,1,1,dw,dh,n%13==0?1:0);
    };
    run(reference::BlitRgb565SurfaceScaledCrop,a);
    run(fixed_layout_blit_utils::BlitRgb565SurfaceScaledCrop,b);
    assert(a==b);checked+=a.size();
  }
  printf("PASS motion histograms, 240 RGB565 comparisons, %zu output positions\n",checked);
}
