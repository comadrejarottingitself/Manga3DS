#pragma once
#include "shared/network_buffer_guard.h"
#include <cstddef>
#include <limits>
#include <vector>

// The index creates an entire paginated list: row buttons, display-ready
// labels, page/height vectors and temporary bidi/wrapping storage. Check a
// conservative estimate while retaining the reader's spare heap.
namespace cbz_chapter_menu_budget {
template<typename Chapter>
bool Estimate(const std::vector<Chapter>&entries,size_t button_size,size_t&charge){
 charge=0;
 if(entries.empty())return true;
 if(entries.size()>4096 || button_size>SIZE_MAX-512)return false;
 const size_t row=button_size+512;
 size_t need=256u*1024u; // wrapping/shaping scratch plus footer data
 for(const auto&ch:entries){
  const size_t n=ch.title.size();
  if(n>512||row>SIZE_MAX-8*(n+1))return false;
  const size_t cost=row+8*(n+1);
  if(cost>SIZE_MAX-need)return false;
  need+=cost;
 }
 charge=need;return true;
}
template<typename Chapter>
bool Allow(const std::vector<Chapter>&entries,size_t button_size){
 size_t estimate=0;
 return Estimate(entries,button_size,estimate)&&
   (!estimate||network_buffer_guard::Allow(0,estimate,estimate,false));
}
}
