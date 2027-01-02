#include "manga_covers.h"
#include "visual/nocturne_v4_engine.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
#include <cstring>
#include <fstream>
#include <chrono>
// Decode a true 288×400 PPM with fine checker detail, produce both outputs
// from that original. Low path must be bit-exact and non-upscaled high.
static std::string source(int w,int h){
 std::string s="P6\n"+std::to_string(w)+" "+std::to_string(h)+"\n255\n";
 for(int y=0;y<h;y++)for(int x=0;x<w;x++){
  const char v=((x/3+y/3)%2)?char(222):char(25);
  s+=v;s+=v;s+=v;
 }
 return s;
}
int main(int argc,char**argv){
 m3::Pixels low,unchanged,hi;
 const auto bytes=source(288,400);
 assert(m3::makeThumbnail(bytes,low,&hi));
 assert(m3::makeThumbnail(bytes,unchanged));
 assert(low==unchanged&&low.size()==35880&&hi.size()==hero_cover::Bytes);
 m3::Pixels direct, directHigh;
 assert(m3::makeThumbnailBytes(reinterpret_cast<const unsigned char*>(bytes.data()),bytes.size(),direct,&directHigh));
 assert(direct==low&&directHigh==hi);
 assert(!m3::makeThumbnailBytes(nullptr,bytes.size(),direct,&directHigh)&&direct.empty()&&directHigh.empty());
 assert(!m3::makeThumbnailBytes(reinterpret_cast<const unsigned char*>(bytes.data()),11,direct));
 int variation=0,detail=0;
 for(unsigned y=0;y<130;y++)for(unsigned x=0;x<91;x++)variation+=std::abs(int(low[3*(y*92+x)])-int(low[3*(y*92+x+1)]));
 for(unsigned y=0;y<200;y++)for(unsigned x=0;x<143;x++)detail+=std::abs(int(hi[3*(y*144+x)])-int(hi[3*(y*144+x+1)]));
 const double avgLow=variation/(130.0*91),avgHi=detail/(200.0*143);
 assert(avgHi>avgLow);
 printf("Synthetic original 288x400: adjacent-pixel detail low %.2f vs HD %.2f; low bytes unchanged=%zu, HD=%zu\n",avgLow,avgHi,low.size(),hi.size());
 for(auto size:{std::make_pair(92,130),std::make_pair(100,300),std::make_pair(300,130)}){
  assert(m3::makeThumbnail(source(size.first,size.second),low,&hi));assert(hi.empty());
 }
 assert(m3::makeThumbnail(bytes,low,&hi,true)&&low.empty()&&hi.size()==hero_cover::Bytes);
 assert(m3::policy::ValidCoverSource(1100,1100)&&!m3::optionalSource(1100,1100));
 assert(!m3::makeThumbnail("corrupt",low,&hi)&&hi.empty());
 std::string tooBig(m3::policy::kMaxCoverBytes+1,'x');assert(!m3::makeThumbnail(tooBig,low,&hi));
 hero_cover::State state;
 state.select("a",100);assert(!state.eligible("a",849));assert(state.eligible("a",850));
 state.attempt("a",850);state.select("b",851);assert(!state.eligible("b",1601));assert(state.eligible("b",5850));
 state.select("a",5851);assert(!state.eligible("a",6601));assert(state.eligible("a",60850));
 assert(m3::makeThumbnail(bytes,low,&hi));state.select("b",60850);
 assert(!state.publish("a",hi)&&!state.get("a"));assert(state.publish("b",hi)&&state.get("b")&&!state.get("a"));
 state.select("c",61000);assert(!state.get("c"));assert(!state.publish("c",hi));state.invalidate("b");assert(!state.get("b"));
 for(int i=0;i<32;i++)state.attempt(std::to_string(i),62000+i);
 assert(state.next>=0&&state.next<16);
 printf("PASS hero dwell, rate, cooldown, stale completion, source-size fallback, exact legacy bytes\n");
 for(int i=1;i<argc;i++){
  std::ifstream file(argv[i],std::ios::binary);std::string input((std::istreambuf_iterator<char>(file)),{});
  assert(!input.empty());m3::Pixels old,lq,hq,only;
  assert(m3::makeThumbnail(input,old));assert(m3::makeThumbnail(input,lq,&hq));
  assert(old==lq&&hq.size()==hero_cover::Bytes);
  assert(m3::makeThumbnailBytes(reinterpret_cast<const unsigned char*>(input.data()),input.size(),direct,&directHigh));
  assert(direct==old&&directHigh==hq);
  assert(m3::makeThumbnail(input,lq,&only,true)&&lq.empty()&&hq==only);
  double times[3]={};for(int mode=0;mode<3;mode++){
   auto start=std::chrono::steady_clock::now();
   for(int j=0;j<20;j++)assert(m3::makeThumbnail(input,lq,mode==0?nullptr:&only,mode==2));
   times[mode]=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/20;
  }
  printf("PASS actual codec %s low %.3f ms dual %.3f ms HD-only %.3f ms (host, 20 each)\n",argv[i],times[0],times[1],times[2]);
 }
}
