#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <string>
#include <vector>
#include <map>
#include <set>
#include "shared/network_buffer_guard.h"
namespace shelfgroup {
// All indexes own integer positions, never copies of URLs or map values.
// Reverse association edges are immutable for all *unused* rows: the
// grouping loop only writes the two rows it has already marked used.
// Verify the live reverse edge at query time as a second safeguard.
template<class Fact> class Index {
 struct Edge {uint32_t target,source;};
 const std::vector<std::string>&raw;
 const std::vector<Fact>&facts;
 std::unique_ptr<uint32_t[]> order;
 std::unique_ptr<Edge[]> reverse;
 size_t count=0,reverseCount=0;
 uint32_t* urls()const{return order.get();}
 uint32_t* keys()const{return order.get()+count;}
 size_t position(const std::string&s)const{
  auto it=std::lower_bound(urls(),urls()+count,s,[&](uint32_t a,const std::string&v){return raw[a]<v;});
  return it!=urls()+count&&raw[*it]==s?size_t(it-urls()):count;
 }
 public:
 Index(const std::vector<std::string>&r,const std::vector<Fact>&f,const std::map<std::string,std::string>&live,bool enable):raw(r),facts(f){
  if(!enable||r.size()<128||r.size()>2048)return;
  if(!network_buffer_guard::Allow(0,r.size()*(sizeof(uint32_t)*2+sizeof(Edge)),2048u*(sizeof(uint32_t)*2+sizeof(Edge)),false))return;
  count=r.size();order.reset(new(std::nothrow) uint32_t[count*2]);reverse.reset(new(std::nothrow) Edge[count]);
  if(!order||!reverse){count=0;order.reset();reverse.reset();return;}
  for(size_t i=0;i<count;++i)urls()[i]=keys()[i]=uint32_t(i);
  std::sort(urls(),urls()+count,[&](uint32_t a,uint32_t b){return raw[a]!=raw[b]?raw[a]<raw[b]:a<b;});
  std::sort(keys(),keys()+count,[&](uint32_t a,uint32_t b){return facts[a].key!=facts[b].key?facts[a].key<facts[b].key:a<b;});
  for(size_t i=0;i<count;++i){
   if(!facts[i].valid)continue;
   const auto it=live.find(raw[i]);if(it==live.end())continue;
   size_t target=position(it->second);if(target==count)continue;
   reverse[reverseCount++]={uint32_t(target),uint32_t(i)};
  }
  std::sort(reverse.get(),reverse.get()+reverseCount,[](const Edge&a,const Edge&b){return a.target!=b.target?a.target<b.target:a.source<b.source;});
 }
 bool complete()const{return count!=0;}
 int Find(size_t i,const std::map<std::string,std::string>&live,const std::set<std::string>&used)const{
  if(!complete()||i>=count)return -1;
  int best=-1;const auto&a=facts[i];const auto&u=raw[i];
  auto eligible=[&](uint32_t j){const auto&b=facts[j];return b.valid&&a.provider!=b.provider&&a.lang==b.lang&&!used.count(raw[j]);};
  if(!a.key.empty()){
   auto it=std::upper_bound(keys(),keys()+count,a.key,[&](const std::string&v,uint32_t k){return v<facts[k].key;});
   while(it!=keys()&&facts[*(it-1)].key==a.key){uint32_t j=*--it;if(int(j)<=best)break;if(eligible(j)){best=int(j);break;}}
  }
  const auto forward=live.find(u);
  if(forward!=live.end()){
   auto it=std::upper_bound(urls(),urls()+count,forward->second,[&](const std::string&v,uint32_t k){return v<raw[k];});
   while(it!=urls()&&raw[*(it-1)]==forward->second){uint32_t j=*--it;if(int(j)<=best)break;if(eligible(j)){best=int(j);break;}}
  }
  const size_t target=position(u);
  if(target!=count){
   auto p=reverse.get();auto it=std::upper_bound(p,p+reverseCount,uint32_t(target),[](uint32_t v,const Edge&e){return v<e.target;});
   while(it!=p&&(it-1)->target==target){uint32_t j=(--it)->source;if(int(j)<=best)break;if(!eligible(j))continue;auto rv=live.find(raw[j]);if(rv!=live.end()&&rv->second==u){best=int(j);break;}}
  }
  return best;
 }
};
}
