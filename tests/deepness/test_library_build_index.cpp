#include "manga_migration.h"
#include "library_build_before.inc"
#include <cassert>
#include <random>
#include <cstdio>
using namespace m3;using namespace std;
int main(){
 vector<string> urls;
 for(int i=1;i<=30;++i){
  string n=to_string(i),slug="fixture-"+to_string(i%8);
  urls.push_back(K+"/manga/"+slug+"."+n);urls.push_back(P+"/manga/"+n+"/"+slug);
  urls.push_back(L+"/manga/ABCDEF/"+slug);urls.push_back(RSITE+"/titles/"+slug);
  urls.push_back(MSITE+"/manga/"+slug);
 }
 urls.push_back("local.cbz");urls.push_back("https://invalid.invalid/no");urls.push_back("");
 mt19937 rng(55719);
 for(int t=0;t<1000;++t){
  mig::LegacyInputs v;vector<string> hist,saved;
  for(size_t n=rng()%80;n--;)v.history.push_back(urls[rng()%urls.size()]);
  for(size_t n=rng()%80;n--;)v.saved.push_back(urls[rng()%urls.size()]);
  for(size_t n=rng()%80;n--;)v.refFiles.push_back(urls[rng()%urls.size()]);
  for(size_t n=rng()%80;n--;){const string&u=urls[rng()%urls.size()];v.downloads.emplace_back(rng()%12?"file-"+to_string(rng()%30)+".cbz":"",u);if(rng()%4)v.downloadChapters.push_back(u+"/c1");}
  if(t%3==0)hist={urls[rng()%urls.size()],urls[rng()%urls.size()]};
  if(t%5==0)saved={urls[rng()%urls.size()]};
  const auto*h=t%3==0?&hist:nullptr;const auto*s=t%5==0?&saved:nullptr;
  auto valid=v;
  for(size_t i=0;i<valid.downloads.size()&&i<valid.downloadChapters.size();++i){
   const auto&u=valid.downloads[i].second;auto&c=valid.downloadChapters[i];
   if(!series(u,base(u))||!chapterOf(c,u)||c.find("..")!=string::npos||c.find_first_of("'\"\\\t\r\n")!=string::npos)c.clear();
  }
  mig::Report a,b;auto x=mig::BuildLibraryFromLegacyBefore(locale::Lang::En,valid,a,h,s),y=mig::BuildLibraryFromLegacy(locale::Lang::En,v,b,h,s);
  assert(uid::SerializeLibrary(x)==uid::SerializeLibrary(y)&&a.Summary()==b.Summary());
 }
 puts("PASS 1000 exact randomized legacy builds incl duplicates, multiple providers/languages, local files, overrides");
}
