#pragma once
#include "shared/network_buffer_guard.h"
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

// ComicInfo chapters are optional. Transfer already allocated titles to
// the Book, rather than duplicating them while the full CBZ index is live.
namespace cbz_chapter_import {
template<typename Chapter,typename Bookmark>
bool Move(std::vector<Bookmark>&source,size_t pages,std::vector<Chapter>&out){
 out.clear();
 size_t count=0;
 for(const auto&b:source)
  if(b.image_index>=0 && (size_t)b.image_index<pages && b.image_index<=UINT16_MAX)++count;
 // Existing local CBZ bounds permit at most 4096 bookmarks.
 if(count>4096 || (count>out.capacity() &&
    !network_buffer_guard::Allow(0,count*sizeof(Chapter)+64,count*sizeof(Chapter)+64,false))){
  std::vector<Bookmark>().swap(source);
  std::vector<Chapter>().swap(out);
  return false;
 }
 if(count>out.capacity())out.reserve(count);
 for(auto&b:source){
  const int page=b.image_index;
  if(page<0 || (size_t)page>=pages || page>UINT16_MAX)continue;
  out.emplace_back();
  auto&c=out.back();c.page=(uint16_t)page;c.level=0;
  c.title.swap(b.title);
 }
 std::vector<Bookmark>().swap(source);
 return true;
}
} // namespace cbz_chapter_import
