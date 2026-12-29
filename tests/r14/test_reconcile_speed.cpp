#include "manga_migration.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <random>
using namespace m3;
using namespace m3::mig;
using namespace std;
#include "before.inc"
static string u(int p,int n,int id=1){
 string k="fixture-title-"+to_string(n);
 switch(p){
 case 0:return P+"/manga/"+to_string(id+1)+"/"+k;
 case 1:return K+"/manga/"+k+"."+to_string(id+1);
 case 2:return L+"/manga/ABCDEF"+to_string(id)+"/"+k;
 case 3:return I+"/ver/manga/"+k+"/00000000-0000-0000-0000-"+to_string(id+100000000000ULL);
 case 4:return RSITE+"/titles/"+k;
 default:return MSITE+"/manga/"+k;
 }
}
static void same(const uid::Library&a,const uid::Library&b){
 assert(a.version==b.version&&a.works.size()==b.works.size());
 assert(uid::SerializeLibrary(a)==uid::SerializeLibrary(b));
 auto x=a.works.begin(),y=b.works.begin();
 for(;x!=a.works.end();++x,++y){
  assert(x->first==y->first&&x->second.id==y->second.id);
  assert(x->second.downloadUrls==y->second.downloadUrls);
 }
}
static void eq(const uid::Library &base,const LegacyInputs &in){
 uid::Library a=base,b=base;Report ra,rb;
 assert(ReconcileLegacyBefore(a,in,ra)==ReconcileLegacy(b,in,rb));
 assert(ra.Summary()==rb.Summary());same(a,b);
}
struct MemFs:Fs{
 map<string,string> files;vector<pair<string,string>> writes;
 bool exists(const string&n)override{return files.count(n);}
 string read(const string&n)override{auto it=files.find(n);return it==files.end()?"":it->second;}
 bool writeAtomic(const string&n,const string&c)override{writes.emplace_back(n,c);files[n]=c;return true;}
 bool remove(const string&n)override{return files.erase(n)>0;}
};
static void fixture(int n,uid::Library&lib,LegacyInputs&in){
 for(int i=0;i<n;++i){
  string url=u(i%6,i,i),id="work-"+to_string(i);
  uid::Work w;w.id=id;w.lang=locale::ProviderLang(providerOf(url));w.normKey=grp::SeriesKey(url);uid::Ref ref;ref.provider=providerOf(url);ref.url=url;ref.slug=uid::ProviderSlug(url);w.refs.push_back(ref);w.history.push_back(url);w.favorites.push_back(url);
  if(i%3==0){string file="local-"+to_string(i)+".cbz";w.downloads.push_back(file);w.downloadUrls.push_back("https://example.test/ch/"+to_string(i));in.downloads.push_back({file,url});in.downloadChapters.push_back(w.downloadUrls.back());}
  lib.works[id]=w;
  in.history.push_back(url);in.saved.push_back(url);in.refFiles.push_back(url);
 }
}
static uint64_t us(){return chrono::duration_cast<chrono::microseconds>(chrono::steady_clock::now().time_since_epoch()).count();}
int main(){
 mt19937 rng(19301);
 for(int t=0;t<500;++t){
  LegacyInputs in;uid::Library base;fixture(rng()%30,base,in);
  // Add valid duplicates under alternate ordered IDs, malformed and empty map
  // IDs, same/different language slug matches, new/missing refs, local files.
  if(!base.works.empty()){
   auto w=base.works.begin()->second;
   string id=t%4==0?"":t%4==1?"0-first":"z-last";
   base.works[id]=w;
  }
  for(int j=0;j<20;++j){
   string x=(rng()%6==0)?"bad":u(rng()%6,rng()%40,rng()%40);
   switch(rng()%4){
   case 0:in.saved.push_back(x);break;
   case 1:in.history.push_back(x);break;
   case 2:in.refFiles.push_back(x);break;
   case 3:in.downloads.push_back({"new-"+to_string(j)+".cbz",x});if(rng()%2)in.downloadChapters.push_back("chapter");break;
   }
  }
  shuffle(in.history.begin(),in.history.end(),rng);
  shuffle(in.saved.begin(),in.saved.end(),rng);
  eq(base,in);
 }
 {uid::Library lib;LegacyInputs in;fixture(4001,lib,in);in.history.resize(5);in.saved.resize(5);in.refFiles.resize(5);in.downloads.resize(5);eq(lib,in);}
 printf("PASS 501 differential reconciliation cases (including 4000-ref cap and mutation fallback)\n");
 for(int n:{240,1000,3000}){
  uid::Library lib;LegacyInputs in;fixture(n,lib,in);eq(lib,in);
  // Measure only reconciliation, no allocation of the copy in timed region.
  double old=0,newer=0;
  for(int k=0;k<3;++k){uid::Library a=lib,b=lib;Report ra,rb;auto t=us();assert(!ReconcileLegacyBefore(a,in,ra));old+=us()-t;t=us();assert(!ReconcileLegacy(b,in,rb));newer+=us()-t;}
  printf("%d known works: old %.3f ms new %.3f ms %.2fx\n",n,old/3000,newer/3000,old/newer);
  // Actual normal-boot LoadOrMigrate differential including filesystem writes.
  MemFs a,b;a.files[kLibraryFile]=uid::SerializeLibrary(lib);a.files["history"]=in.history.front()+"\n";a.files["saved"]=in.saved.front()+"\n";b=a;
  uid::Library x,y;Report rx,ry;
  auto t=us();const bool oldOk=LoadOrMigrateBefore(a,in,x,rx);const auto oldBoot=us()-t;
  t=us();const bool newOk=LoadOrMigrate(b,in,y,ry);const auto newBoot=us()-t;
  assert(oldOk==newOk);same(x,y);assert(rx.Summary()==ry.Summary()&&a.files==b.files&&a.writes==b.writes);
  printf("%d known works LoadOrMigrate (in-memory filesystem): %.3f -> %.3f ms\n",n,oldBoot/1000.,newBoot/1000.);
 }
 puts("PASS exact library data/report and filesystem writes in actual known-boot LoadOrMigrate");
}
