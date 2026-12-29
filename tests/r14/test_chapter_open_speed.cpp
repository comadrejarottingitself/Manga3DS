#include "manga_grouping.h"
#include "manga_search_unified.h"
#include "manga_shared_progress.h"
#include <cassert>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <random>
using namespace m3;
using namespace std;
static map<string,string> unifiedAlternates;
static uid::Library libraryUnified;
static vector<prog::Record> sharedProgCache;
static int loads=0,parses=0,alternates=0;
static vector<string> logs;
static void loadSharedProgress(){++loads;}
namespace audit19{void httpf(const char*fmt,...){char b[512];va_list a;va_start(a,fmt);vsnprintf(b,sizeof b,fmt,a);va_end(a);logs.emplace_back(b);}}
namespace m3{namespace chap{static Key CountedParse(const string&s){++parses;return Parse(s);}}}
#include "registered.inc"
static string registeredAlternateFor(const string&u){++alternates;return registeredImpl(u);}
#include "identity.inc"
#define Parse CountedParse
#include "before.inc"
#include "after.inc"
#undef Parse
static string purl(string slug,int id){return P+"/manga/"+to_string(id+1)+"/"+slug;}
static string kurl(string slug,int id){return K+"/manga/"+slug+"."+to_string(id+1);}
static string pchap(string n){return P+"/chapters/1-2/fixture-chapter-"+n;}
static string kchap(string n){return K+"/manga/fixture.1/c"+n;}
static uid::Ref ref(const string&u){uid::Ref r;r.url=u;r.provider=providerOf(u);return r;}
static void work(const string&key,initializer_list<string>urls){uid::Work w;w.id=key;for(const auto&u:urls)w.refs.push_back(ref(u));libraryUnified.works[key]=move(w);}
static prog::Record rec(string work,string ch,unsigned long long stamp){prog::Record r;r.workKey=work;r.chapterUrl=ch;r.provider=providerOf(ch);r.page=2;r.count=12;r.stamp=stamp;r.file="Online - fixture";return r;}
struct Result{int idx,load,parse,alt;vector<string> log;};
static Result run(bool candidate,const string&parent,const List&chapters){
 loads=parses=alternates=0;logs.clear();int i=candidate?logicalChapterIndex(parent,chapters):logicalChapterIndexBefore(parent,chapters);
 return {i,loads,parses,alternates,logs};
}
static void eq(const string&p,const List&chapters){
 assert(workKeyCandidatesBefore(p)==workKeyCandidates(p));
 auto a=run(false,p,chapters),b=run(true,p,chapters);
 assert(a.idx==b.idx&&a.log==b.log&&a.load==b.load);
 assert(b.parse<=a.parse&&b.alt<=a.alt);
}
static int fullNames=0;
#include "names.inc"
static string filenameOld(string p,string ch){++fullNames;return filenameBefore(std::move(p),std::move(ch));}
static string filenameNew(string p,string ch){++fullNames;return filename(std::move(p),std::move(ch));}
#include "match.inc"
static void eqMatch(const string &p,const List&chapters,const List&mark){
 fullNames=0;int x=match12Before(p,chapters,mark),old=fullNames;
 fullNames=0;int y=match12(p,chapters,mark),now=fullNames;
 assert(x==y&&now<=old);
}
static uint64_t us(){return chrono::duration_cast<chrono::microseconds>(chrono::steady_clock::now().time_since_epoch()).count();}
int main(){
 const string parent=purl("fixture",1),alternate=kurl("fixture",1),different=kurl("another-title",3);
 for(int i=0;i<240;++i)work("work-"+to_string(i),{purl("other-"+to_string(i),i)});
 work("fixture-work",{parent,alternate});
 List c={pchap("1"),pchap("2"),pchap("2.1"),pchap("2.10"),pchap("3"),pchap("extra"),pchap("prologue"),pchap("bad")};
 auto keys=workKeyCandidates(parent);assert(!keys.empty());
 eq(parent,c);eq("",c);eq(parent,{});
 const vector<string> nums={"1","2","2.1","2.10","3","extra","prologue","bad","2.0","0","99"};
 mt19937 rng(87214);
 for(int t=0;t<500;++t){
  unifiedAlternates.clear();
  if(t%3==0)unifiedAlternates[parent]=different;
  if(t%5==0)unifiedAlternates[parent]=purl("same-provider",3);
  if(t%7==0)unifiedAlternates[alternate]=parent;
  const string p=t%4==0?alternate:t%4==1?parent:t%4==2?different:"";
  auto candidates=workKeyCandidates(p);sharedProgCache.clear();
  for(unsigned j=0,n=rng()%30;j<n;++j){
   string k=(candidates.empty()||rng()%4==0)?"other-work":candidates[rng()%candidates.size()];
   string num=nums[rng()%nums.size()];sharedProgCache.push_back(rec(k,rng()%2?pchap(num):kchap(num),rng()%30));
  }
  List chapters;for(unsigned j=0,n=rng()%40;j<n;++j)chapters.push_back(rng()%2?pchap(nums[rng()%nums.size()]):kchap(nums[rng()%nums.size()]));
  eq(p,chapters);
 }
 puts("PASS 503 differential chapter restoration cases: exact candidates, result, audit log and progress-load calls; no extra parsing/registry scans");
 unifiedAlternates.clear();
 for(int n:{30,100,300,1000})for(int mode=0;mode<3;++mode){
  List chapters;for(int i=1;i<=n;++i)chapters.push_back(pchap(to_string(i)));
  sharedProgCache.clear();
  if(mode>0)for(int j=0;j<240;++j)sharedProgCache.push_back(rec("unrelated-"+to_string(j),pchap("1"),j));
  if(mode==2)sharedProgCache.push_back(rec(workIdentityKey(parent),kchap(to_string(n/2)),1000));
  eq(parent,chapters);
  auto a=run(false,parent,chapters),b=run(true,parent,chapters);const int rep=n<=300?30:10;
  auto s=us();for(int k=0;k<rep;k++)run(false,parent,chapters);double old=double(us()-s)/rep;
  s=us();for(int k=0;k<rep;k++)run(true,parent,chapters);double fast=double(us()-s)/rep;
  printf("%d chapters mode=%d old %.3f ms new %.3f ms parses %d->%d alternate scans %d->%d\n",n,mode,old/1000,fast/1000,a.parse,b.parse,a.alt,b.alt);
 }
 // Existing resume markers: exact first match, duplicate chapter URLs, malformed
 // suffixes and original unique-number fallback. Filename format unchanged.
 mt19937 gen(7319);
 for(int t=0;t<400;++t){
  string p=t%3==0?parent:t%3==1?alternate:"odd parent/中文?";
  List chapters;for(unsigned j=0,n=gen()%50;j<n;++j)chapters.push_back(gen()%2?pchap(nums[gen()%nums.size()]):kchap(nums[gen()%nums.size()]));
  for(auto &ch:chapters)assert(filename(p,ch)==filenameBefore(p,ch));
  string mark=chapters.empty()?"":filename(p,chapters[gen()%chapters.size()]);
  switch(t%6){case 0:break;case 1:mark+="x";break;case 2:if(mark.size()>8)mark[mark.size()-7]='F';break;case 3:mark="legacy - 2 p.cbz";break;case 4:mark="";break;case 5:if(!chapters.empty())chapters.insert(chapters.begin(),chapters.front());break;}
  eqMatch(p,chapters,{p,mark});eqMatch(p,chapters,{different,mark});
 }
 // Find an actual deterministic FNV32 collision between distinct chapter URLs,
 // then show the prefilter still compares complete filename and respects order.
 std::map<unsigned,string> seen;string h1,h2;
 for(unsigned i=0;i<200000&&h1.empty();++i){
  string ch=P+"/chapters/1-2/fixture-"+to_string(gen())+"-chapter-"+to_string(i);
  unsigned h=filenameHash(ch);auto it=seen.find(h);
  if(it==seen.end())seen.emplace(h,ch);else if(it->second!=ch&&filename(parent,it->second)!=filename(parent,ch)){h1=it->second;h2=ch;}
 }
 assert(!h1.empty()&&filenameHash(h1)==filenameHash(h2));
 eqMatch(parent,{h1,h2,h2},{parent,filename(parent,h2)});
 assert(match12(parent,{h1,h2,h2},{parent,filename(parent,h2)})==1);
 puts("PASS 801 exact match12 cases including actual FNV32 collision and duplicate/order/fallback");
 for(int n:{30,100,300,1000}){
  List chapters;for(int i=1;i<=n;++i)chapters.push_back(pchap(to_string(i)));
  List mark={parent,filename(parent,chapters.back())};eqMatch(parent,chapters,mark);
  int rep=n<=300?100:30;fullNames=0;auto s=us();for(int k=0;k<rep;k++)match12Before(parent,chapters,mark);double old=double(us()-s)/rep;int oldNames=fullNames/rep;
  fullNames=0;s=us();for(int k=0;k<rep;k++)match12(parent,chapters,mark);double fast=double(us()-s)/rep;int newNames=fullNames/rep;
  printf("%d chapter exact resume old %.3f ms new %.3f ms full filenames %d->%d\n",n,old/1000,fast/1000,oldNames,newNames);
 }

}
