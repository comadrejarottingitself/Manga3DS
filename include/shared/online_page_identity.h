#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
namespace online_page_identity {
using Entry=std::pair<uint32_t,size_t>;
using Index=std::vector<Entry>;
constexpr size_t kThreshold=128;
inline uint32_t Hash(const std::string&url){
 uint32_t h=2166136261u;for(unsigned char c:url)h=(h^c)*16777619u;return h;
}
inline Index Build(const std::vector<std::string>&pages){
 Index index;if(pages.size()<kThreshold)return index;
 index.reserve(pages.size());for(size_t i=0;i<pages.size();++i)index.emplace_back(Hash(pages[i]),i);std::sort(index.begin(),index.end());
 return index;
}
// Hashes are only a rejection filter. Every candidate must match its full
// original URL; collision and duplicate page identity remain exact.
template<class Callback>
inline bool Visit(const Index&index,const std::vector<std::string>&pages,const std::string&url,uint32_t h,Callback cb){
 if(index.empty()){for(size_t i=0;i<pages.size();++i)if(pages[i]==url&&cb(i))return true;return false;}
 auto pos=std::lower_bound(index.begin(),index.end(),h,[](const Entry&e,uint32_t wanted){return e.first<wanted;});
 for(;pos!=index.end()&&pos->first==h;++pos)if(pos->second<pages.size()&&pages[pos->second]==url&&cb(pos->second))return true;
 return false;
}
inline bool Contains(const Index&index,const std::vector<std::string>&pages,const std::string&url,uint32_t h){
 return Visit(index,pages,url,h,[](size_t){return true;});
}
}
