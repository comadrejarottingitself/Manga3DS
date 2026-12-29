#pragma once
#include "formats/cbz/cbz_types.h"
#include "shared/string_utils.h"

namespace cbz_legacy_progress {
// Prior Manga3DS CBZ indexes included only JPG/JPEG/PNG. The same named current archive may contain additional WebP entries. If its
// old-format count equals the saved count, infer the old ordinal; this is a
// suggested page, not proof that the archive has never been replaced. Never
// extrapolate when counts/format disagree.
inline int MapWebpPage(const std::vector<CbzPageEntry> &entries,int savedPage,int savedCount) {
#if defined(M3_COVER_CODECS)
  if(savedCount<=0||savedPage<0||savedPage>=savedCount||entries.size()>65535||
     (size_t)savedCount>=entries.size())return -1;
  int legacyCount=0,mapped=-1;
  for(size_t i=0;i<entries.size();++i){
    const char *name=entries[i].normalized_path.c_str();
    if(HasExtCI(name,".webp"))continue;
    if(!HasExtCI(name,".jpg")&&!HasExtCI(name,".jpeg")&&!HasExtCI(name,".png"))return -1;
    if(legacyCount==savedPage)mapped=(int)i;
    ++legacyCount;
  }
  return legacyCount==savedCount?mapped:-1;
#else
  (void)entries;(void)savedPage;(void)savedCount;
  return -1;
#endif
}
}
