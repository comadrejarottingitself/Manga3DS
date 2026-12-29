#include "manga_grouping.h"
#include "manga_search_unified.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <map>
#include <string>
using namespace m3;
using namespace std;
static map<string,string> unifiedAlternates;
static uid::Library libraryUnified;
static List results,feed,feedK,feedR,feedM,history,saved;
static int loads=0,lookups=0;
static List load(const string&name){++loads;return name=="history"?history:saved;}
#include "lookup.inc"
// Measure actual resolver calls, not memo helper time alone.
static string countedLookup(const string&u){++lookups;return reliableAlternateFor(u);}
#define reliableAlternateFor countedLookup
#include "memo.inc"
#undef reliableAlternateFor
static string purl(string slug,int id=1){return "https://mangapill.com/manga/"+to_string(id)+"/"+slug;}
static string kurl(string slug,int id=1){return "https://mangakatana.com/manga/"+slug+"."+to_string(id);}
static uid::Ref ref(const string&u){uid::Ref r;r.url=u;r.provider=providerOf(u);return r;}
static void work(const string&key,initializer_list<string> urls){uid::Work w;w.id=key;for(const auto&u:urls)w.refs.push_back(ref(u));libraryUnified.works[key]=move(w);}
static uint64_t us(){return chrono::duration_cast<chrono::microseconds>(chrono::steady_clock::now().time_since_epoch()).count();}
int main(){
 // Synthetic fixture: real provider URL grammar, no network or manga content.
 for(int i=0;i<1000;i++)work("work-"+to_string(i),{purl("library-fixture-"+to_string(i),i+10)});
 for(int i=0;i<300;i++){
  history.push_back(kurl("historic-fixture-"+to_string(i),i+1));
  saved.push_back(kurl("favorite-fixture-"+to_string(i),i+1));
 }
 for(int i=0;i<30;i++)results.push_back(kurl("search-fixture-"+to_string(i),i+1));
 for(int i=0;i<24;i++){feed.push_back(purl("feed-fixture-"+to_string(i),i+1));feedK.push_back(kurl("feed-fixture-"+to_string(i),i+1));}
 const string absent=purl("absent-fixture",5000);
 const string target=purl("target-fixture",5001), first=kurl("target-fixture",82), second=kurl("alternate-fixture",83);
 const string exactKey=purl("different-work",5002);
 PaintAlternateMemo memo;
 // Miss then repeated paints, negative cached without a fake match.
 lookups=loads=0;
 assert(memo.Find(absent).empty());
 for(int i=0;i<20;i++)assert(memo.Find(absent).empty());
 assert(lookups==1&&loads==2);
 // Search updates from absent to known alternate. Actions always call live.
 unifiedAlternates[absent]=second;
 assert(reliableAlternateFor(absent)==second);
 memo.Clear();assert(memo.Find(absent)==second);
 unifiedAlternates.erase(absent);
 memo.Clear();assert(memo.Find(absent).empty());
 // Registered library alternate, explicit map has priority over the library.
 work("target-work",{target,first});
 assert(memo.Find(target)==first);
 unifiedAlternates[target]=second;
 assert(reliableAlternateFor(target)==second);
 memo.Clear();assert(memo.Find(target)==second);
 // Exact identity: a different provider URL or slash is not the cached key.
 assert(memo.Find(exactKey).empty());
 assert(memo.Find(target)==second);
 assert(memo.Find(target+"/")==reliableAlternateFor(target+"/"));
 // A fresh lifecycle doesn't retain any old entry; miss and hit re-evaluated.
 PaintAlternateMemo fresh;
 lookups=0;
 assert(fresh.Find(target)==second&&lookups==1);
 // Chapter seed is the same live result already computed by controller.
 lookups=0;fresh.Remember(target,reliableAlternateFor(target));
 for(int i=0;i<30;i++)assert(fresh.Find(target)==second);
 assert(lookups==0);
 // Oversized malformed inputs never grow the bounded memo.
 const string huge(2048,'x');
 fresh.Remember(huge,"");assert(!fresh.valid);
 // A 120-frame idle/focus animation with a stable unresolved alternate.
 // Compare actual lookup implementation against exact paint memo; no I/O
 // injected: load() copies the in-memory legacy lists, just like memo-hit UI.
 constexpr int frames=120;
 string sink;
 lookups=loads=0;auto t0=us();
 for(int i=0;i<frames;i++)sink=countedLookup(absent);
 auto oldUs=us()-t0;auto oldLoads=loads,oldCalls=lookups;
 assert(sink.empty()&&oldCalls==frames&&oldLoads==2*frames);
 lookups=loads=0;PaintAlternateMemo paint;t0=us();
 for(int i=0;i<frames;i++)sink=paint.Find(absent);
 auto newUs=us()-t0;
 assert(sink.empty()&&lookups==1&&loads==2);
 printf("120 same-hero paints: live lookup calls=%d -> %d, legacy lists=%d -> %d, host resolver time=%llu -> %llu us\n",oldCalls,lookups,oldLoads,loads,(unsigned long long)oldUs,(unsigned long long)newUs);
 // Mixed stable phases with map insertion/removal, result changes and fresh scope.
 // Equal output versus direct live resolver for each frame.
 PaintAlternateMemo mixed;
 for(int phase=0;phase<8;phase++){
  if(phase%2)unifiedAlternates[absent]=second;else unifiedAlternates.erase(absent);
  mixed.Clear(); // actual home search-sync invalidation
  for(int i=0;i<20;i++){
   const string&u=i%7==0?target:absent;
   assert(mixed.Find(u)==reliableAlternateFor(u));
  }
 }
 puts("PASS negative/positive lookup, exact identity, live action, invalidation, bounded memory");
}
