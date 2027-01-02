#pragma once
#include "manga_unified.h"
#include "manga_search_unified.h"
#include <algorithm>
#include <memory>
#include <new>
#include "shared/network_buffer_guard.h"
namespace m3 {
// Short-lived lookup for a single shelf rebuild. It owns no URL strings and
// must not survive mutations of the input Library. It mirrors the first
// compatible reference in the existing map/refs iteration order.
class RegisteredPairIndex03 {
 struct Entry { const std::string* url; const std::string* alternate; size_t order; };
 std::unique_ptr<Entry[]> entries_;
 size_t count_=0;
 bool complete_=true;
 public:
 static constexpr size_t kMaxEntries=2048;
 explicit RegisteredPairIndex03(const uid::Library&lib,bool enabled=true){
  if(!enabled){complete_=false;return;}
  // Allocate at most the number of eligible references, once. This index
  // is optional; low or fragmented heap retains the exact linear fallback.
  size_t capacity=0;
  for(const auto&kv:lib.works){const size_t n=kv.second.refs.size();if(n<2)continue;capacity+=std::min(n,kMaxEntries-capacity);if(capacity==kMaxEntries)break;}
  if(!capacity)return;
  if(!network_buffer_guard::Allow(0,capacity*sizeof(Entry),kMaxEntries*sizeof(Entry),false)){complete_=false;return;}
  entries_.reset(new(std::nothrow) Entry[capacity]);if(!entries_){complete_=false;return;}
  for(const auto&kv:lib.works){
   const auto&refs=kv.second.refs;if(refs.size()<2)continue;
   for(size_t i=0;i<refs.size();++i)
    for(size_t j=0;j<refs.size();++j){
     if(i==j||!suni::CompatiblePair(refs[i].url,refs[j].url))continue;
     if(count_>=capacity){entries_.reset();count_=0;complete_=false;return;}
     entries_[count_]={&refs[i].url,&refs[j].url,count_};++count_;break;
    }
  }
  std::sort(entries_.get(),entries_.get()+count_,[](const Entry&a,const Entry&b){
   if(*a.url!=*b.url)return *a.url<*b.url;
   return a.order<b.order;
  });
 }
 bool complete()const{return complete_;}
 const std::string* Find(const std::string&url)const{
  if(!count_)return nullptr;
  const auto it=std::lower_bound(entries_.get(),entries_.get()+count_,url,
   [](const Entry&e,const std::string&v){return *e.url<v;});
  return it!=entries_.get()+count_&&*it->url==url?it->alternate:nullptr;
 }
};
}
