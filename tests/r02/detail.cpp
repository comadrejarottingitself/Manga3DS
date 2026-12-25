#include "formats/cbz/manga_detail.h"
#include "manga_reader_options.h"
#include <cassert>
#include <chrono>
#include <vector>
#include <algorithm>
#include <cstdio>
static uint16_t gray(unsigned v){return ((v>>1)*2049)|(v<<5);}
int main(){
 for(int m=0;m<256;m++){
  manga_reader::Options o;o.model=m;o.capable=m<6 && m!=3;
  o.resolve();assert(o.wide==(m==2||m==4||m==5));
  assert(o.streamGpu()==(m<6));
  assert(o.textureBudget()==(o.modern()?4194304u:2097152u));
  o.gpuAuto=false;assert(!o.streamGpu());o.gpuAuto=true;
  o.gpuFault=true;assert(!o.streamGpu());o.gpuFault=false;
  o.profile=3;o.resolve();assert(o.wide==o.capable);
  o.profile=1;o.resolve();assert(!o.streamGpu());assert(!o.wide && o.strength()==0 && o.floorIndex(false)==2);
 }
 for(int w:{1,2,3,240,360,540,2048,2049}){
  int h=w==540?900:400;
  std::vector<uint16_t> src(w*h,gray(55));
  for(int y=0;y<h;y++)for(int x=0;x<w;x++){
    if(x%11==1)src[y*w+x]=gray(21);
    if(x%11==3)src[y*w+x]=0xf800;
  }
  auto dst=src;
  assert(!manga_detail::sharpen(dst.data(),dst.size()-1,w,h,1));
  assert(!manga_detail::sharpen(dst.data(),dst.size(),w,h,0)&&src==dst);
  if(w<3 || w>2048){assert(!manga_detail::sharpen(dst.data(),dst.size(),w,h,1));continue;}
  std::vector<double> times;
  for(int i=0;i<41;++i){
    dst=src;
    auto t=std::chrono::steady_clock::now();
    assert(manga_detail::sharpen(dst.data(),dst.size(),w,h,1));
    times.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count());
    assert(dst[w+1]<src[w+1] && dst[1]==src[1]);
    if(w>5)assert(dst[w+3]==0xf800 && dst[w+5]==src[w+5]);
  }
  std::sort(times.begin(),times.end());
  printf("PC synthetic %dx%d median %.3f ms p95 %.3f ms\n",w,h,times[20],times[38]);
 }
}
