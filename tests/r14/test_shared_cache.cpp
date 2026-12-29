#include "../../source/shared/manga_online.cpp"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <thread>
#include <fstream>
#include <iterator>
#include "formats/cbz/cbz_decode.h"
// Block exactly the deliberate full-page compact allocation, proving the
// production service lock is released and reservation survives cancellation.
static std::atomic<bool> intercept{false},entered{false},releaseAlloc{false};
void* operator new(size_t n){if(n==5u*1024u*1024u&&intercept.exchange(false)){entered=true;while(!releaseAlloc.load())std::this_thread::yield();}if(void*p=std::malloc(n))return p;throw std::bad_alloc();}
void operator delete(void*p)noexcept{std::free(p);}
void operator delete(void*p,size_t)noexcept{std::free(p);}
using namespace manga_online;
static void invariant(){Guard g(&service().lock);size_t sum=0;for(auto &c:cache)sum+=c.bytes.capacity();assert(sum==cacheBytes);assert(cacheBytes+RetiredBytesLocked()+reservedCacheBytes<=budget);}
static CbzPageEntry page(std::string c,std::string u){CbzPageEntry e;e.path=u;e.normalized_path=c;return e;}
static SharedBytes put(const std::string &url,size_t n,size_t reserve,unsigned char val,bool expect=true){std::vector<unsigned char> data(n,val);data.reserve(reserve);SharedBytes result;bool stored=false;size_t total=0;int count=0;assert(StoreReceived(generation,url,data,result,nullptr,stored,total,count));assert(result&&result->size()==n&&(*result)[0]==val&&stored==expect);invariant();return result;}
int main(int argc,char **argv){assert(argc==2);std::ifstream in(argv[1],std::ios::binary);std::string jpg((std::istreambuf_iterator<char>(in)),{});assert(!jpg.empty());std::string c="https://example.invalid/chapter",u=c+"/a",v=c+"/b",w=c+"/c";Prepare("fixture.cbz",c,{u,v,w});auto p=page(c,u);std::string body=jpg;body.reserve(2*1024*1024);size_t initial=body.capacity();assert(Prime15(c,u,std::move(body)));assert(cacheBytes==initial&&cache.front().bytes.string&&cache.front().bytes.capacity()==initial);invariant();SharedBytes first,second,third;assert(ReadShared(p,&first,jpg.size()));assert(first&&first->size()==jpg.size()&&std::equal(first->begin(),first->end(),(const unsigned char*)jpg.data()));assert(cache.front().bytes.vector==first&&cacheBytes==first->capacity());assert(ReadShared(p,&second,jpg.size())&&first.get()==second.get());std::vector<unsigned char> legacy;assert(Read(p,&legacy,jpg.size())&&legacy==*first);std::atomic<bool> cancel{true};assert(!ReadShared(p,&third,jpg.size(),&cancel)&&!third);assert(!ReadShared(p,&third,jpg.size()-1)&&!third);cancel=false;
 // A real decoded bitmap from the same pinned bytes before/after Prepare+eviction.
 CbzDecodedPage expected,actual;assert(DecodeCbzPageImage(*first,0,400,240,&expected));Prepare("replacement.cbz",c+"2",{u});invariant();assert(cache.empty()&&RetiredBytesLocked()==first->capacity());assert(!ReadShared(p,&third,jpg.size())&&!third);assert(DecodeCbzPageImage(*first,0,400,240,&actual));assert(expected.original_width==actual.original_width&&expected.original_height==actual.original_height&&expected.source_bitmap.pixels==actual.source_bitmap.pixels);first.reset();second.reset();assert(RetiredBytesLocked()==0);
 const size_t M=1024*1024;Prepare("new.cbz",c,{u,v,w});auto a=put(u,5*M,8*M,7);assert(a->capacity()==5*M&&cacheBytes==5*M);auto b=put(v,6*M,8*M,9);assert(b->capacity()==6*M&&cacheBytes==11*M);auto d=put(w,2*M,2*M,11,false);assert(cacheBytes==11*M&&cache.size()==2&&RetiredBytesLocked()==0&&(*a)[0]==7&&(*b)[0]==9);d.reset();a.reset();b.reset();invariant();auto e=put(w,2*M,2*M,11);assert(ReadShared(page(c,w),&third,2*M)&&third==e);e.reset();third.reset();invariant();
 // Reject stale generation and a pre-cancelled store without publishing bytes.
 std::vector<unsigned char> stale(100,77);SharedBytes rejected;bool stored=false;size_t tot=0;int cnt=0;assert(!StoreReceived(generation-1,w,stale,rejected,nullptr,stored,tot,cnt)&&!rejected);cancel=true;assert(!StoreReceived(generation,w,stale,rejected,&cancel,stored,tot,cnt)&&!rejected);invariant();
 // While a real compact allocation is blocked, Prepare can acquire the
 // service lock, invalidate the old generation, and prevent publication.
 Prepare("alloc-race.cbz",c,{u});std::vector<unsigned char> blocked(5*M,0x33);blocked.reserve(8*M);
 cancel=false;entered=false;releaseAlloc=false;intercept=true;bool completed=true;SharedBytes blockedResult;bool cached=false;size_t bytesUsed=0;int pagesUsed=0;unsigned oldGen=generation;
 std::thread allocThread([&]{completed=StoreReceived(oldGen,u,blocked,blockedResult,&cancel,cached,bytesUsed,pagesUsed);});
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);while(!entered&&std::chrono::steady_clock::now()<deadline)std::this_thread::yield();assert(entered);{Guard g(&service().lock);assert(reservedCacheBytes==5*M);}cancel=true;Prepare("alloc-race-new.cbz",c+"2",{u});{Guard g(&service().lock);assert(reservedCacheBytes==5*M);}releaseAlloc=true;allocThread.join();assert(!completed&&!blockedResult&&!cached&&reservedCacheBytes==0);invariant();
 // Concurrent hit and cache generation changes never invalidate returned ownership.
 cancel=false;for(int i=0;i<200;++i){Prepare("round.cbz",c,{u});assert(Prime15(c,u,jpg));SharedBytes snapshot;assert(ReadShared(p,&snapshot,jpg.size()));std::thread t([&]{Prepare("round2.cbz",c+"2",{u});});assert(std::equal(snapshot->begin(),snapshot->end(),(const unsigned char*)jpg.data()));t.join();assert(std::equal(snapshot->begin(),snapshot->end(),(const unsigned char*)jpg.data()));snapshot.reset();invariant();}assert(RetiredBytesLocked()==0&&reservedCacheBytes==0);
 // Repeated hot-cache microbench, exact identity and byte sink.
 Prepare("bench.cbz",c,{u});for(size_t n:{M,2*M}){auto q=put(u,n,n,42);volatile unsigned sink=0;auto begin=std::chrono::steady_clock::now();for(int i=0;i<1000;++i){SharedBytes read;assert(ReadShared(p,&read,n)&&read.get()==q.get());sink+=(*read)[i];}printf("cache-hit payload=%zu 1000calls_us=%lld sink=%u\n",n,(long long)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-begin).count(),(unsigned)sink);q.reset();}invariant();puts("PASS exact prime charge/compact 5-6MiB/retired budget fallback/dedup/legacy/cancel/gen/eviction and real decoded pixels");}
