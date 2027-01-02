#include "manga_parse.h"
#include "manga_registered_pairs.h"
#include <cassert>
#include <iostream>
using namespace m3;
std::string oldLookup(const uid::Library&lib,const std::string&u){
 for(const auto&kv:lib.works){const auto&refs=kv.second.refs;for(size_t i=0;i<refs.size();++i)
 if(refs[i].url==u)for(size_t j=0;j<refs.size();++j)if(i!=j&&suni::CompatiblePair(u,refs[j].url))return refs[j].url;}
 return "";
}
int main(){
 uid::Library lib;std::vector<std::string> urls;
 for(int i=1;i<=800;++i){
  auto& w=lib.works[std::to_string(i)];const auto key=std::to_string(i);
  uid::Ref a,b;a.url="https://mangakatana.com/manga/fixture-"+key+"."+key;b.url="https://mangapill.com/manga/"+key+"/fixture-"+key;
  w.refs.push_back(a);urls.push_back(a.url);
  if(i%4==0){w.refs.push_back(b);urls.push_back(b.url);}
 }
 RegisteredPairIndex03 idx(lib);assert(idx.complete());
 for(const auto&u:urls){const auto*p=idx.Find(u); assert(oldLookup(lib,u)==(p?*p:""));}
 assert(!idx.Find("https://mangakatana.com/manga/missing.9999"));
 for(int i=801;i<2100;++i){auto& w=lib.works[std::to_string(i)];const auto key=std::to_string(i);uid::Ref a,b;a.url="https://mangakatana.com/manga/fixture-"+key+"."+key;b.url="https://mangapill.com/manga/"+key+"/fixture-"+key;w.refs={a,b};}
 RegisteredPairIndex03 overflow(lib);assert(!overflow.complete());
 std::cout<<"PASS 1000 exact registered alternate lookups, 2048-entry fallback\n";
}
