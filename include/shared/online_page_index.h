// Manga3DS online page index: bounded, exact order, single ownership of strings.
#pragma once
#include "formats/cbz/cbz_types.h"
#include "manga_policy.h"
#include "shared/network_buffer_guard.h"
namespace online_page_index {
inline bool Build(const std::vector<std::string>&pages,const std::string&referer,std::vector<CbzPageEntry>&entries,bool*memoryFailure=nullptr){
 if(memoryFailure)*memoryFailure=false;
 entries.clear();
 constexpr size_t maxUrl=2048;
 constexpr size_t maxBytes=m3::policy::kMaxPages*(sizeof(CbzPageEntry)+2*maxUrl+64);
 if(pages.empty()||pages.size()>m3::policy::kMaxPages||referer.size()>maxUrl)return false;
 // The old loop created two temporary strings, then copied them again.
 // Charge both eventual strings and allocator overhead, conservatively
 // retaining spare heap for image decode and the other worker.
 size_t charge=pages.size()*sizeof(CbzPageEntry);
 for(const auto&url:pages){
  if(url.empty()||url.size()>maxUrl)return false;
  charge+=url.size()+referer.size()+64;
 }
 if(!network_buffer_guard::Allow(0,charge,maxBytes,false)){if(memoryFailure)*memoryFailure=true;return false;}
 entries.reserve(pages.size());
 for(const auto&url:pages){
  entries.emplace_back();
  auto&e=entries.back();e.path=url;e.normalized_path=referer;
 }
 return true;
}
} // namespace online_page_index
