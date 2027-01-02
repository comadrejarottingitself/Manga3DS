#pragma once
#include "manga_unified.h"
#include "manga_search_unified.h"
#include <algorithm>
#include <vector>
namespace m3 {
// Short-lived lookup for a single shelf rebuild. It owns no URL strings and
// must not survive mutations of the input Library. It mirrors the first
// compatible reference in the existing map/refs iteration order.
class RegisteredPairOld {
 struct Entry { const std::string* url; const std::string* alternate; size_t order; };
 std::vector<Entry> entries_;
 bool complete_=true;
 public:
 static constexpr size_t kMaxEntries=2048;
 explicit RegisteredPairOld(const uid::Library&lib,bool enabled=true){
  if(!enabled){complete_=false;return;}
  for(const auto&kv:lib.works){
   const auto&refs=kv.second.refs;if(refs.size()<2)continue;
   for(size_t i=0;i<refs.size();++i)
    for(size_t j=0;j<refs.size();++j){
     if(i==j||!suni::CompatiblePair(refs[i].url,refs[j].url))continue;
     if(entries_.size()>=kMaxEntries){entries_.clear();complete_=false;return;}
     entries_.push_back({&refs[i].url,&refs[j].url,entries_.size()});break;
    }
  }
  std::sort(entries_.begin(),entries_.end(),[](const Entry&a,const Entry&b){
   if(*a.url!=*b.url)return *a.url<*b.url;
   return a.order<b.order;
  });
 }
 bool complete()const{return complete_;}
 const std::string* Find(const std::string&url)const{
  const auto it=std::lower_bound(entries_.begin(),entries_.end(),url,
   [](const Entry&e,const std::string&v){return *e.url<v;});
  return it!=entries_.end()&&*it->url==url?it->alternate:nullptr;
 }
};
}
