#include <cassert>
#include <algorithm>
#include <vector>
#include <list>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <random>
#include <cstddef>
#include <cstring>
// Measure actual heap requests/lifetime for the exact extracted old/new
// StoreCacheLocked function. No instrumentation inside either function.
struct alignas(std::max_align_t) Allocation { size_t n; };
static size_t live=0,peak=0;
void* operator new(size_t n){auto *p=static_cast<Allocation*>(malloc(sizeof(Allocation)+n));if(!p)abort();p->n=n;live+=n;peak=std::max(live,peak);return p+1;}
void operator delete(void* ptr) noexcept{if(ptr){auto*p=static_cast<Allocation*>(ptr)-1;live-=p->n;free(p);}}
void operator delete(void* p,size_t) noexcept{operator delete(p);}
using namespace std;
struct Cached {string url,bytes;};
static const size_t budget=12u*1024u*1024u,maxPages=12;
namespace before { static list<Cached> cache;static size_t cacheBytes=0;
#include "before.inc"
}
namespace after { static list<Cached> cache;static size_t cacheBytes=0;
#include "after.inc"
}
static void eq(){assert(before::cacheBytes==after::cacheBytes&&before::cache.size()==after::cache.size());auto x=before::cache.begin();auto y=after::cache.begin();size_t charge=0;for(;x!=before::cache.end();++x,++y){assert(x->url==y->url&&x->bytes==y->bytes&&x->bytes.capacity()==y->bytes.capacity());charge+=x->bytes.capacity();}assert(charge==before::cacheBytes&&charge<=budget);}
static void reset(){before::cache.clear();after::cache.clear();before::cacheBytes=after::cacheBytes=0;}
struct Measurement{size_t before,after,oldFinal,newFinal;};
static Measurement put(const string&url,const vector<unsigned char>&input){size_t base=live;peak=live;bool ok=before::StoreCacheLocked(url,input);size_t prev=peak-base;size_t oldFinal=live;
 base=live;peak=live;bool ok2=after::StoreCacheLocked(url,input);size_t next=peak-base;assert(ok==ok2);eq();return {prev,next,oldFinal,live};}
static void realistic(size_t n){reset();vector<unsigned char> v(n,0x53);int count=std::min(budget/n,maxPages);for(int i=0;i<count;++i){v[0]=i;put("https://example.invalid/fixture/"+to_string(i),v);}assert(before::cacheBytes==n*count);auto x=put("https://example.invalid/fixture/new",v);assert(x.before>=n&&x.after<1024);printf("body=%zu cache=%zu peak_extra_before=%zu peak_extra_after=%zu final=%zu\n",n,before::cacheBytes,x.before,x.after,before::cacheBytes);}
int main(){for(size_t n:{512u*1024u,1024u*1024u,2u*1024u*1024u,3u*1024u*1024u,6u*1024u*1024u})realistic(n);
 // Exact cap boundary, duplicate replacement, entry-count cap, LRU promotion,
 // rejected oversize stores, no eviction and SSO capacity arithmetic.
 mt19937 gen(729);size_t nCases=0;for(int test=0;test<40;++test){reset();for(int i=0;i<80;++i){auto u="https://example.invalid/fixture/"+to_string(gen()%19);size_t choices[]={1,8,15,16,63,2400,131072,524288,1048576,2097152,3145728,6291456,6291457};size_t n=choices[gen()%13];vector<unsigned char> v(n,(unsigned char)i);if(i%5==0&&!before::cache.empty()){auto a=before::cache.end(),b=after::cache.end();--a;--b;before::cache.splice(before::cache.begin(),before::cache,a);after::cache.splice(after::cache.begin(),after::cache,b);}put(u,v);++nCases;}}
 reset();printf("PASS %zu exact LRU/cache-byte cases, allocation peak measured\n",nCases);}
