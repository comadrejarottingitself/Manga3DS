#pragma once
#include <stdint.h>
namespace manga_reader {
// Main thread only. No formatting, SD operations or allocation in record().
struct MotionHist {
  uint32_t bins[257]={}, n=0, peak=0;
  void add(unsigned long long ms){
    ++bins[ms>256?256:ms]; ++n;
    if(ms>peak)peak=ms>0xffffffffu?0xffffffffu:(uint32_t)ms;
  }
  unsigned percentile(unsigned pct)const{
    if(!n)return 0;
    uint64_t count=0;
    for(unsigned i=0;i<257;++i){
      count+=bins[i];if(count*100>=uint64_t(n)*pct)return i;
    }
    return 256;
  }
};
struct Motion {
  MotionHist intervals,draw,present,first,total;
  unsigned slow=0;
  void record(uint64_t start,uint64_t before,uint64_t now,uint64_t previous){
    if(before<start || now<before)return;
    draw.add(before-start);present.add(now-before);total.add(now-start);
    if(previous && now>=previous){
      intervals.add(now-previous);
      if(now-previous>50)++slow;
    }else first.add(now-start);
  }
};
inline Motion &motion(bool gpu){static Motion values[2];return values[gpu?1:0];}
}
