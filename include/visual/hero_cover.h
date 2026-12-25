#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <cstddef>
namespace hero_cover {
static constexpr int Width=144,Height=200;
static constexpr std::size_t Bytes=std::size_t(Width)*Height*3;
static constexpr uint32_t DwellMs=750,GlobalGapMs=5000,KeyGapMs=60000;
static constexpr uint64_t OptionalMaxPixels=1200000;
static constexpr size_t MaxKeyBytes=2048;
// One selected artwork payload; a small bounded cooldown history has no
// image bytes. All selection/storage methods are called by the menu owner,
// worker owns detached build buffers and publishes only after completion.
struct State {
 std::string focus,key;
 std::vector<unsigned char> pixels;
 struct Attempt {std::string key;uint32_t time=0;};
 Attempt attempts[16];
 int next=0;
 uint32_t since=0,last=0;
 bool requested=false;
 void select(const std::string& u,uint32_t now){if(u.size()>MaxKeyBytes){focus.clear();return;}if(focus!=u){focus=u;since=now;}}
 bool selected(const std::string& u)const{return !u.empty()&&focus==u;}
 const unsigned char* get(const std::string& u)const{return key==u&&pixels.size()==Bytes?pixels.data():nullptr;}
 bool eligible(const std::string& u,uint32_t now) const {
  if(!selected(u)||get(u)||now-since<DwellMs||(requested&&now-last<GlobalGapMs))return false;
  for(const auto& a:attempts)if(a.key==u&&now-a.time<KeyGapMs)return false;
  return true;
 }
 void attempt(const std::string& u,uint32_t now){
  if(u.empty()||u.size()>MaxKeyBytes)return;
  requested=true;last=now;
  for(auto& a:attempts)if(a.key==u){a.time=now;return;}
  attempts[next].key=u;attempts[next].time=now;next=(next+1)%16;
 }
 void invalidate(const std::string& u){if(key==u){key.clear();pixels.clear();}}
 bool publish(const std::string& u,std::vector<unsigned char>& high){
  if(!selected(u)||high.size()!=Bytes)return false;
  // Swap to preserve precisely one installed vector and recycle staging.
  key=u;pixels.swap(high);return true;
 }
};
}
