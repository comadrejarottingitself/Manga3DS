#include "manga_online.h"
#include "manga_net_metrics.h"
#include "manga_policy.h"
#include "shared/network_buffer_guard.h"
#include "shared/online_page_index.h"
#include "shared/online_page_identity.h"
#include "manga_audit19.h"
#include "manga_parse.h"
#include "manga_image_probe.h"
#include "stb_image.h"
#include <3ds.h>
#include <curl/curl.h>
#include <malloc.h>
#include <cstdlib>
#include <algorithm>
#include <list>
#include <set>
#include <cstdio>
#include <new>
#include <string>
#include <vector>
#include <utility>
#include <time.h>
#ifndef __arm__
#include <chrono>
#endif
namespace manga_online {
namespace {
#ifdef __arm__
inline uint64_t NowUs(){return (uint64_t)svcGetSystemTick()/268u;}
#else
inline uint64_t NowUs(){return (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
#endif
struct Service {
 u32 *mem = nullptr; bool ready = false; bool hooksInstalled = false; LightLock lock,logLock,shareLock;
 CURLSH *share = nullptr;
 std::atomic<uint64_t> lockCount{0},lockWaitTotalUs{0},lockWaitMaxUs{0};
 std::atomic<uint64_t> lockHoldTotalUs{0},lockHoldMaxUs{0},lockContended{0};
 Service() { LightLock_Init(&lock); LightLock_Init(&logLock); LightLock_Init(&shareLock); }
 ~Service() {
  if (share) { curl_share_cleanup(share); share=nullptr; }
  if (ready) { curl_global_cleanup(); socExit(); }
  free(mem);
 }
};
void ShareLock(CURL *,curl_lock_data,curl_lock_access,void *user){
 Service *s=static_cast<Service*>(user);
 if(s)LightLock_Lock(&s->shareLock);
}
void ShareUnlock(CURL *,curl_lock_data,void *user){
 Service *s=static_cast<Service*>(user);
 if(s)LightLock_Unlock(&s->shareLock);
}
Service &service() { static Service s; return s; }
inline void AtomicMax(std::atomic<uint64_t> &slot,uint64_t value){
 uint64_t old=slot.load(std::memory_order_relaxed);
 while(old<value&&!slot.compare_exchange_weak(old,value,std::memory_order_relaxed)){}
}
struct Guard {
 LightLock *l; uint64_t waitUs=0,holdStartUs=0;
 explicit Guard(LightLock *v):l(v){
  const uint64_t before=NowUs();
  LightLock_Lock(l);
  holdStartUs=NowUs();
  waitUs=holdStartUs-before;
 }
 ~Guard(){
  const uint64_t hold=NowUs()-holdStartUs;
  Service &s=service();
  s.lockCount.fetch_add(1,std::memory_order_relaxed);
  s.lockWaitTotalUs.fetch_add(waitUs,std::memory_order_relaxed);
  s.lockHoldTotalUs.fetch_add(hold,std::memory_order_relaxed);
  if(waitUs>=1000)s.lockContended.fetch_add(1,std::memory_order_relaxed);
  AtomicMax(s.lockWaitMaxUs,waitUs);
  AtomicMax(s.lockHoldMaxUs,hold);
  LightLock_Unlock(l);
 }
};
std::string identity, referer;
std::vector<std::string> pages;
online_page_identity::Index pageIdentity;
// Prediction stores preserve immutable string allocations. Only legacy
// vector readers convert them, outside the service lock.
struct CacheBuffer {
 SharedBytes vector;
 std::shared_ptr<const std::string> string;
 CacheBuffer() = default;
 explicit CacheBuffer(std::string &&body):string(std::make_shared<const std::string>(std::move(body))){}
 explicit CacheBuffer(SharedBytes body):vector(std::move(body)){}
 explicit CacheBuffer(std::shared_ptr<const std::string> body):string(std::move(body)){}
 size_t size() const { return vector?vector->size():string?string->size():0; }
 size_t capacity() const { return vector?vector->capacity():string?string->capacity():0; }
};
struct Cached { std::string url; CacheBuffer bytes; };
std::list<Cached> cache;
// A page evicted while a reader still owns it remains a cache-originated
// allocation until its last reader releases it. Count it separately from
// the resident LRU, including across chapter generations.
struct RetiredPayload {
 std::weak_ptr<const std::vector<unsigned char>> vector;
 std::weak_ptr<const std::string> string;
 size_t charge;
};
std::list<RetiredPayload> retiredPayloads;
size_t RetiredBytesLocked(){
 size_t live=0;
 for(auto i=retiredPayloads.begin();i!=retiredPayloads.end();){
  if(i->vector.expired()&&i->string.expired())i=retiredPayloads.erase(i);
  else{live+=i->charge;++i;}
 }
 return live;
}
void RetirePayloadLocked(const CacheBuffer &bytes){
 if(bytes.vector&&bytes.vector.use_count()>1)retiredPayloads.push_back(RetiredPayload{bytes.vector,{},bytes.capacity()});
 else if(bytes.string&&bytes.string.use_count()>1)retiredPayloads.push_back(RetiredPayload{{},bytes.string,bytes.capacity()});
}
size_t cacheBytes=0;
size_t reservedCacheBytes=0; unsigned generation=0;
// Exact page URL identity, scoped to this Prepare generation. A fresh open
// permits retry if the provider replaced the image. Bounded by pages.size().
std::vector<unsigned char> rejectedDimensions;
struct PreviousIndex {
 bool active=false;
 std::string identity,referer;
 std::vector<std::string> pages;
 online_page_identity::Index pageIdentity;
 std::vector<unsigned char> rejected;
 void clear(){
  active=false;std::string().swap(identity);std::string().swap(referer);
  std::vector<std::string>().swap(pages);online_page_identity::Index().swap(pageIdentity);std::vector<unsigned char>().swap(rejected);
 }
};
PreviousIndex previousIndex;

void RejectDimensionsLocked(unsigned gen,const std::string &url){
 if(gen!=generation)return;
 online_page_identity::Visit(pageIdentity,pages,url,online_page_identity::Hash(url),[](size_t i){rejectedDimensions[i]=1;return false;});
}
bool DimensionsRejectedLocked(const std::string &url,uint32_t hash){
 return online_page_identity::Visit(pageIdentity,pages,url,hash,[](size_t i){return rejectedDimensions[i]!=0;});
}
std::atomic<size_t> budget{12u*1024u*1024u};
std::atomic<size_t> maxPages{12};
std::atomic<bool> lowMemory{false};
const size_t kAdoptedCap = 3u*1024u*1024u;

// A matching in-flight predictive transfer handed over by the main thread.
// Only the claiming reader touches CURL handle/multi/body after handoff.
struct Transfer19 {
 std::string url, referer, body;
 CURLM *multi = nullptr;
 CURL *handle = nullptr;
 uint32_t transferId=0;
 uint64_t started = 0;
 unsigned generation = 0;
 bool claimed = false;
 bool retired = false;
};
std::list<Transfer19*> adopted19;
std::set<uint32_t> transferSeen19;
// In-flight deduplication for concurrent Read() calls targeting the same URL+generation.
std::set<std::pair<unsigned, uint32_t>> inflight19;
struct InflightGuard {
 unsigned gen; uint32_t urlId; bool active = false;
 LightLock *lock;
 InflightGuard(LightLock *l, unsigned g, uint32_t id): gen(g), urlId(id), lock(l) {}
 ~InflightGuard() { release(); }
 void acquire() { active = true; inflight19.insert({gen, urlId}); }
 void release() {
  if (!active) return;
  active = false;
  Guard guard(lock);
  inflight19.erase({gen, urlId});
 }
 InflightGuard(const InflightGuard&) = delete;
 InflightGuard& operator=(const InflightGuard&) = delete;
};

struct MainCancelState {
 Connection *connection; std::atomic<bool> cancelled{false};
 explicit MainCancelState(Connection*c):connection(c){if(c)c->wasCancelled=false;}
 bool poll(){if(connection&&connection->mainCancel&&connection->mainCancel()){cancelled.store(true,std::memory_order_release);connection->wasCancelled=true;}return cancelled.load(std::memory_order_acquire);}
};
struct Sink { std::vector<unsigned char> *bytes; size_t cap; const std::atomic<bool> *cancelFlag; MainCancelState *main; };
int Progress(void* opaque,curl_off_t,curl_off_t,curl_off_t,curl_off_t){auto*s=static_cast<Sink*>(opaque);if(s->main&&s->main->poll())return 1;return s->cancelFlag&&s->cancelFlag->load(std::memory_order_acquire); }
size_t Receive(char *data,size_t size,size_t n,void *opaque) {
 Sink &s=*static_cast<Sink*>(opaque);
 if (!size || !n) return 0;
 if (s.bytes->size()>s.cap || n>(s.cap-s.bytes->size())/size) return 0;
 size_t count=size*n; const unsigned char *p=reinterpret_cast<unsigned char*>(data);
 const size_t needed=s.bytes->size()+count;
 if(needed>s.bytes->capacity()){
  if(!network_buffer_guard::Allow(s.bytes->capacity(),needed,s.cap,false))return 0;
  s.bytes->reserve(std::min(s.cap,std::max(needed,s.bytes->capacity()*2)));
 }
 s.bytes->insert(s.bytes->end(),p,p+count); return count;
}
uint32_t UrlHash(const std::string &url){return online_page_identity::Hash(url);}
bool PageImageInfo(const unsigned char *d,size_t size,int &w,int &h){
 // A successful HTTP transfer and a readable header do not establish that
 // the page is complete. Reject truncated bodies before caching them; a
 // same-chapter reopen otherwise reuses the same broken compressed bytes.
 // Keep other existing stb-recognized image formats (e.g. GIF/BMP) unchanged.
 if(!d||!size)return false;
 const bool webp=m3::isWebp(d,size);
 const bool jpg=size>=3&&d[0]==0xff&&d[1]==0xd8&&d[2]==0xff;
 const bool png=size>=8&&d[0]==0x89&&!memcmp(d+1,"PNG\r\n\x1a\n",7);
 if((jpg||png||webp)&&!m3::imageCompleteBytes(d,size))return false;
 if(webp)return m3::webpInfo(d,size,&w,&h);
 int n=0;
 return stbi_info_from_memory(d,(int)size,&w,&h,&n)!=0;
}
bool PageImageInfo(const std::string &body,int &w,int &h){
 return PageImageInfo(reinterpret_cast<const unsigned char*>(body.data()),body.size(),w,h);
}
void SleepTick(){
#ifdef __3DS__
 svcSleepThread(2000000LL);
#else
 struct timespec ts={0,2000000};
 nanosleep(&ts,nullptr);
#endif
}
// Preserve the normal 150ms retry backoff, but let a cancelled worker wake
// promptly. Use a monotonic deadline rather than a count of short sleeps.
bool WaitRetryBackoff(const std::atomic<bool> *cancelFlag,MainCancelState *main=nullptr){
 if(!cancelFlag){svcSleepThread(150000000LL);return true;}
 const uint64_t retryUntil=NowUs()+150000u;
 while(!cancelFlag->load(std::memory_order_acquire)){
  if(main&&main->poll())return false;
  const uint64_t now=NowUs();if(now>=retryUntil)return !cancelFlag->load(std::memory_order_acquire);
  svcSleepThread((s64)std::min<uint64_t>(retryUntil-now,10000u)*1000LL);
 }
 return false;
}
void DetachTransfer(Transfer19 *t){
 if(!t)return;
 if(t->multi&&t->handle)curl_multi_remove_handle(t->multi,t->handle);
 if(t->handle){curl_easy_cleanup(t->handle);t->handle=nullptr;}
 if(t->multi){curl_multi_cleanup(t->multi);t->multi=nullptr;}
}
size_t ReceiveTransfer(char *ptr,size_t size,size_t n,void *opaque){
 Transfer19 *t=static_cast<Transfer19*>(opaque);
 if(!t||!size||!n)return 0;
 if(t->body.size()>kAdoptedCap || n>(kAdoptedCap-t->body.size())/size)return 0;
 if(!network_buffer_guard::Allow(t->body.capacity(),t->body.size()+size*n,kAdoptedCap,true))return 0;
 t->body.append(ptr,size*n);return size*n;
}
// Cache budget counts capacity, not only payload: capacity is the memory the
// cache actually keeps alive across moves.
// Keep R18 pre-eviction: remove exactly the inevitable entries before a
// compact full-page allocation. Called under lock, no image allocation here.
bool EvictForLocked(const std::string &url,size_t charge){
 size_t pinned=0;
 for(const auto &c:cache)if((c.bytes.vector&&c.bytes.vector.use_count()>1)||(c.bytes.string&&c.bytes.string.use_count()>1))pinned+=c.bytes.capacity();
 // If even evicting every unpinned resident could not make room, leave
 // the LRU intact and use ordinary non-cache ownership for this read.
 if(RetiredBytesLocked()+reservedCacheBytes+pinned+charge>budget)return false;
 for(auto i=cache.begin();i!=cache.end();++i)if(i->url==url){
  RetirePayloadLocked(i->bytes);cacheBytes-=i->bytes.capacity();cache.erase(i);break;
 }
 while(!cache.empty()&&(cache.size()>=maxPages||cacheBytes+RetiredBytesLocked()+reservedCacheBytes+charge>budget)){
  RetirePayloadLocked(cache.back().bytes);cacheBytes-=cache.back().bytes.capacity();cache.pop_back();
 }
 return cacheBytes+RetiredBytesLocked()+reservedCacheBytes+charge<=budget;
}
bool StoreCacheBufferLocked(const std::string &url,const CacheBuffer &bytes){
 if((!bytes.vector&&!bytes.string)||bytes.size()>budget/2||bytes.capacity()>budget/2)return false;
 const size_t charge=bytes.capacity();
 if(!EvictForLocked(url,charge))return false;
 cache.push_front(Cached{url,bytes});cacheBytes+=charge;
 return true;
}
bool StoreCacheSharedLocked(const std::string &url,const SharedBytes &bytes){
 return StoreCacheBufferLocked(url,CacheBuffer(bytes));
}
// Caller supplies the original policy charge separately when converting a
// moved predictive string, so previously rejected oversized capacity stays rejected.
bool StoreReceived(unsigned gen,const std::string &url,std::vector<unsigned char> &data,
                   SharedBytes &payload,const std::atomic<bool> *cancelFlag,bool &stored,size_t &cachedTotal,int &cachedPages){
 const size_t count=data.size();
 bool compact=!lowMemory.load(std::memory_order_relaxed)&&count<=budget/2 && data.capacity()!=count &&
    network_buffer_guard::Allow(0,count,count,false);
 struct Reservation {size_t size=0;~Reservation(){if(size){Guard guard(&service().lock);reservedCacheBytes-=size;}}} reservation;
 const auto current=[&](){return gen==generation&&!(cancelFlag&&cancelFlag->load(std::memory_order_acquire));};
 if(compact){
  {Guard guard(&service().lock);if(!current())return false;compact=EvictForLocked(url,count);if(compact){reservedCacheBytes+=count;reservation.size=count;}}
 }
 if(compact){
  // Match R18's exact-sized cached copy, but do not allocate under the lock.
  payload=std::make_shared<const std::vector<unsigned char>>(data.begin(),data.end());
  std::vector<unsigned char>().swap(data);
 }else payload=std::make_shared<const std::vector<unsigned char>>(std::move(data));
 {Guard guard(&service().lock);reservedCacheBytes-=reservation.size;reservation.size=0;if(!current()){payload.reset();return false;}
  stored=StoreCacheSharedLocked(url,payload);cachedTotal=cacheBytes;cachedPages=(int)cache.size();}
 return true;
}
bool AdoptHookImpl(AdoptedTransferSource &src){
 if(src.url.empty()||!src.multi||!src.handle)return false;
 Transfer19 *t=new (std::nothrow) Transfer19;
 if(!t){
  audit19::allocFailure("adopt_transfer",sizeof(Transfer19),"no_memory");
  return false;
 }
 // If anything throws before publication, only our node is released; the
 // caller still owns the CURL handles and body on false.
 struct PendingDelete { Transfer19 *p; ~PendingDelete(){delete p;} } pending{t};
 t->transferId=src.transferId;t->url=src.url;t->referer=src.referer;t->started=src.started;
 t->multi=static_cast<CURLM*>(src.multi);t->handle=static_cast<CURL*>(src.handle);
 uint32_t adoptedUrlId=0;size_t adoptedBytes=0;
 {
  // Validate, capture generation, publish and take over the handle under the
  // same lock. The old two-lock sequence could validate before Prepare and
  // publish afterwards, leaving a transfer with a stale referer in adopted19.
  Guard guard(&service().lock);
  if(src.referer!=referer||!online_page_identity::Contains(pageIdentity,pages,src.url,UrlHash(src.url)))return false;
  t->generation=generation;
  adopted19.push_back(t);
  t->body.swap(src.body);
  adoptedUrlId=UrlHash(t->url);adoptedBytes=t->body.size();
  curl_easy_setopt(t->handle,CURLOPT_WRITEFUNCTION,ReceiveTransfer);
  curl_easy_setopt(t->handle,CURLOPT_WRITEDATA,t);
  pending.p=nullptr;
 }
 audit19::eventf("adopt_transfer",-1,"url_id=%08x bytes=%lu",adoptedUrlId,(unsigned long)adoptedBytes);
 return true;
}
bool WarmImpl(const std::string &chapter,const std::string &url){
 Guard guard(&service().lock);
 if(chapter!=referer)return false;
 for(const auto &item:cache)if(item.url==url)return true;
 return false;
}
// Claimed transfers belong to the worker. Clean up other handles outside the cache lock.
void RetireLocked(std::list<Transfer19*> &retired){
 for(auto it=adopted19.begin();it!=adopted19.end();){
  auto current=it++;
  (*current)->retired=true;
  if(!(*current)->claimed)retired.splice(retired.end(),adopted19,current);
 }
}
void ReleaseRetired(std::list<Transfer19*> &retired){
 for(auto t:retired){
  audit19::prediction("release_transfer",-1,UrlHash(t->url),"stale");
  DetachTransfer(t);delete t;
 }
}
void DropImpl(){
 std::list<Transfer19*> retired;
 {Guard guard(&service().lock);RetireLocked(retired);}
 ReleaseRetired(retired);
}
// Caller holds service.lock. Publish once before any reader starts.
void InstallHookLocked(Service &s){
 if(s.hooksInstalled)return;
 adoptHook()=&AdoptHookImpl;warmHook()=&WarmImpl;releaseHook()=&DropImpl;
 s.hooksInstalled=true;
}
// Always retires a claimed Transfer19, including stack unwinding on host OOM.
struct OwnedTransfer {
 Transfer19 *t=nullptr;
 explicit OwnedTransfer(Transfer19 *v):t(v){}
 ~OwnedTransfer(){
  if(!t)return;
  {Guard guard(&service().lock);adopted19.remove(t);}
  DetachTransfer(t);delete t;
 }
 void release(){t=nullptr;}
 OwnedTransfer(const OwnedTransfer&)=delete;
 OwnedTransfer& operator=(const OwnedTransfer&)=delete;
};
bool FinishAdopted(Transfer19 *t,const CbzPageEntry &entry,SharedBytes *out,size_t max_bytes,const std::atomic<bool> *cancelFlag,MainCancelState *main,std::shared_ptr<const std::string> *stringResult){
 OwnedTransfer owned(t);
 const uint32_t urlId=UrlHash(entry.path);
 const size_t initial=t->body.size();
 CURLcode rc=CURLE_OK;bool done=false;
 // Keep the original libcurl deadline. A busy socket can wake hundreds
 // of times in a fraction of a second, so iterations are not a timer.
 while(!done){
  if((main&&main->poll())||(cancelFlag&&cancelFlag->load(std::memory_order_acquire))){
   // No curl call is executing. A replacement reader may reclaim this same
   // multi and prefix. Menu, shutdown and generation changes retire it.
   Guard guard(&service().lock);
   if(!main&&!t->retired && t->generation==generation && osGetTime()-t->started<15000){
    audit19::httpf("transfer_park open_id=%llu transfer_id=%u bytes=%lu url_id=%08x\n",
       (unsigned long long)audit19::currentId(),(unsigned)t->transferId,(unsigned long)t->body.size(),urlId);
    t->claimed=false;owned.release();return false;
   }
   rc=CURLE_ABORTED_BY_CALLBACK;break;
  }
  int running=0;
  CURLMcode mc=curl_multi_perform(t->multi,&running);
  if(mc!=CURLM_OK){rc=CURLE_FAILED_INIT;break;}
  if(!running){
   int pending=0;CURLMsg *msg=nullptr;
   while((msg=curl_multi_info_read(t->multi,&pending)))if(msg->msg==CURLMSG_DONE&&msg->easy_handle==t->handle){rc=msg->data.result;done=true;break;}
   if(!done)rc=CURLE_RECV_ERROR;
   break;
  }
  int numfds=0;
  if(curl_multi_wait(t->multi,nullptr,0,50,&numfds)!=CURLM_OK){rc=CURLE_RECV_ERROR;break;}
  if(!numfds)SleepTick();
 }
 if(!done&&rc==CURLE_OK)rc=CURLE_OPERATION_TIMEDOUT;
 long status=0;if(t->handle)curl_easy_getinfo(t->handle,CURLINFO_RESPONSE_CODE,&status);
 double dns=0,tcp=0,tls=0,first=0,total=0;long connections=0,redirects=0;
 if(t->handle){
  curl_easy_getinfo(t->handle,CURLINFO_NAMELOOKUP_TIME,&dns);
  curl_easy_getinfo(t->handle,CURLINFO_CONNECT_TIME,&tcp);
  curl_easy_getinfo(t->handle,CURLINFO_APPCONNECT_TIME,&tls);
  curl_easy_getinfo(t->handle,CURLINFO_STARTTRANSFER_TIME,&first);
  curl_easy_getinfo(t->handle,CURLINFO_TOTAL_TIME,&total);
  curl_easy_getinfo(t->handle,CURLINFO_NUM_CONNECTS,&connections);
  curl_easy_getinfo(t->handle,CURLINFO_REDIRECT_COUNT,&redirects);
 }
 manga_net::RecordHttp((uint64_t)t->body.size(),connections,redirects,
   rc==CURLE_OPERATION_TIMEDOUT,false,
   long(dns*1000),long(tcp*1000),long(tls*1000),long(first*1000),long(total*1000),
   rc==CURLE_OK&&status==200,rc==CURLE_ABORTED_BY_CALLBACK);
 int w=0,hgt=0;
 bool image=rc==CURLE_OK&&status==200&&!t->body.empty()&&PageImageInfo(t->body,w,hgt);
 bool ok=image&&m3::policy::ValidOnlinePageSource(reinterpret_cast<const unsigned char*>(t->body.data()),t->body.size(),w,hgt);
 if(!ok&&image){Guard guard(&service().lock);RejectDimensionsLocked(t->generation,entry.path);}
 if(ok&&t->body.size()>max_bytes)ok=false;
 const long xferMs=(total>first&&first>0)?long((total-first)*1000):0;
 audit19::httpf("transfer19 open_id=%llu url_id=%08x provider=%c operation=page source=prediction_reuse transfer_id=%u status=%ld curl=%d start_bytes=%lu bytes=%lu dns_ms=%ld connect_ms=%ld tls_ms=%ld first_ms=%ld xfer_ms=%ld total_ms=%ld new=%ld redir=%ld duplicate=0\n",
   (unsigned long long)audit19::currentId(),urlId,m3::providerLog(t->referer),(unsigned)t->transferId,status,(int)rc,(unsigned long)initial,(unsigned long)t->body.size(),
   long(dns*1000),long(tcp*1000),long(tls*1000),long(first*1000),xferMs,long(total*1000),connections,redirects);
 if(!ok||rc!=CURLE_OK||status!=200||t->body.empty()){
  const char *reason=rc==CURLE_ABORTED_BY_CALLBACK?"cancel":rc!=CURLE_OK?"transfer":status!=200?"http":t->body.empty()?"empty":t->body.size()>max_bytes?"limit":image?"dimensions":"format";
  audit19::httpf("page19 open_id=%llu url_id=%08x status=%ld curl=%d bytes=%lu reason=%s source=prediction_reuse\n",
    (unsigned long long)audit19::currentId(),urlId,status,(int)rc,(unsigned long)t->body.size(),reason);
  return false;
 }
 // Decode readers take ownership of the validated string directly. Legacy
 // vector readers retain the bounded copy, outside the service lock.
 const size_t originalCharge=t->body.capacity();
 const size_t bodySize=t->body.size();
 bool genOk=false,stored=false;size_t cachedTotal=0;int cachedPages=0;
 {Guard guard(&service().lock);if(t->retired || t->generation!=generation || (cancelFlag&&cancelFlag->load(std::memory_order_acquire)))return false;}
 CacheBuffer payload;
 if(stringResult)payload=CacheBuffer(std::move(t->body));
 else {
  if(!network_buffer_guard::Allow(0,bodySize,bodySize,false)){
   audit19::allocFailure("adopted_copy",bodySize,"heap_budget");return false;
  }
  payload=CacheBuffer(std::make_shared<const std::vector<unsigned char>>(t->body.begin(),t->body.end()));
  std::string().swap(t->body);
 }
 {
  Guard guard(&service().lock);
  if(!t->retired && t->generation==generation && !(cancelFlag&&cancelFlag->load(std::memory_order_acquire))){
   genOk=true;
   if(originalCharge<=budget/2)stored=StoreCacheBufferLocked(entry.path,payload);
   cachedTotal=cacheBytes;cachedPages=(int)cache.size();
  }
 }
 if(!genOk){
  audit19::httpf("page19 open_id=%llu url_id=%08x status=%ld curl=%d bytes=%lu reason=generation source=prediction_reuse\n",
    (unsigned long long)audit19::currentId(),urlId,status,(int)CURLE_OK,(unsigned long)bodySize);
  return false;
 }
 if(stringResult)*stringResult=std::move(payload.string);
 else *out=std::move(payload.vector);
 if(!stored){
  audit19::httpf("cache19 open_id=%llu url_id=%08x result=cache_rejected reason=size source=prediction_reuse bytes=%lu cache_bytes=%lu cache_pages=%d\n",
    (unsigned long long)audit19::currentId(),urlId,(unsigned long)bodySize,(unsigned long)cachedTotal,cachedPages);
  return true;
 }
 audit19::httpf("cache19 open_id=%llu url_id=%08x result=store source=prediction_reuse bytes=%lu cache_bytes=%lu cache_pages=%d\n",
   (unsigned long long)audit19::currentId(),urlId,(unsigned long)bodySize,(unsigned long)cachedTotal,cachedPages);
 return true;
}
}
const char *Folder(){return "manga-online:";}
bool IsVirtual(const std::string &p){return p.compare(0,14,"manga-online:/")==0;}
void SetLowMemory(bool enabled){Guard guard(&service().lock);lowMemory.store(enabled,std::memory_order_relaxed);budget.store(enabled?4u*1024u*1024u:12u*1024u*1024u,std::memory_order_relaxed);maxPages.store(enabled?6u:12u,std::memory_order_relaxed);while(!cache.empty()&&(cache.size()>maxPages||cacheBytes+RetiredBytesLocked()+reservedCacheBytes>budget)){RetirePayloadLocked(cache.back().bytes);cacheBytes-=cache.back().bytes.capacity();cache.pop_back();}}
bool InitNetwork(){
 Service &s=service(); Guard guard(&s.lock); if(s.ready)return true;
 InstallHookLocked(s);
 s.mem=static_cast<u32*>(memalign(4096,1024*1024));
 if(!s.mem){audit19::allocFailure("network_buffer",1024*1024,"no_memory");return false;}
 if(R_FAILED(socInit(s.mem,1024*1024))){free(s.mem);s.mem=nullptr;return false;}
 if(curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK){socExit();free(s.mem);s.mem=nullptr;return false;}
 s.share=curl_share_init();
 if(s.share){
  curl_share_setopt(s.share,CURLSHOPT_LOCKFUNC,ShareLock);
  curl_share_setopt(s.share,CURLSHOPT_UNLOCKFUNC,ShareUnlock);
  curl_share_setopt(s.share,CURLSHOPT_USERDATA,&s);
  const bool dnsOk=curl_share_setopt(s.share,CURLSHOPT_SHARE,CURL_LOCK_DATA_DNS)==CURLSHE_OK;
  const bool tlsOk=curl_share_setopt(s.share,CURLSHOPT_SHARE,CURL_LOCK_DATA_SSL_SESSION)==CURLSHE_OK;
  if(!dnsOk&&!tlsOk){curl_share_cleanup(s.share);s.share=nullptr;}
 }
 s.ready=true;return true;
}
void AttachShare(void *handle){
 Service &s=service(); CURL *h=static_cast<CURL*>(handle);
 if(h&&s.share)curl_easy_setopt(h,CURLOPT_SHARE,s.share);
}
static bool PrepareImpl(const std::string &file,const std::string &chapter,const std::vector<std::string> &urls,std::vector<std::string>*owned,bool retainPrevious){
 constexpr size_t maxUrl=2048,maxFile=1024;
 constexpr size_t cap=m3::policy::kMaxPages*(sizeof(std::string)+sizeof(online_page_identity::Entry)+maxUrl+64)+8192;
 if(file.empty()||file.size()>maxFile||chapter.size()>maxUrl||urls.empty()||urls.size()>m3::policy::kMaxPages)return false;
 size_t charge=urls.size()+file.size()+chapter.size()+128;
 if(!owned)charge+=urls.size()*sizeof(std::string);
 if(urls.size()>=online_page_identity::kThreshold)charge+=urls.size()*sizeof(online_page_identity::Entry);
 for(const auto&url:urls){if(url.empty()||url.size()>maxUrl)return false;if(!owned)charge+=url.size()+64;}
 std::list<Transfer19*> retired;
 size_t observedCacheBytes=0,cacheCapacity=0;int observedCachePages=0;
 {
  Guard guard(&service().lock);
  InstallHookLocked(service());
  // Only one incoming chapter can be in preparation at a time.
  if(retainPrevious&&previousIndex.active)return false;
  const bool same=identity.size()==14+file.size()&&identity.compare(0,14,"manga-online:/")==0&&
   identity.compare(14,file.size(),file)==0&&referer==chapter&&pages==urls;
  if(!same){
   // Allocate the new identity and index before changing any reader state.
   // If heap pressure makes this unsafe, the currently displayed chapter,
   // its cache and in-flight requests stay completely valid.
   if(!network_buffer_guard::Allow(0,charge,cap,false))return false;
   std::string next=std::string(Folder())+"/"+file,nextRef=chapter;
   std::vector<std::string> nextPages;
   if(!owned)nextPages=urls;
   auto nextIdentity=online_page_identity::Build(owned?urls:nextPages);
   std::vector<unsigned char> nextRejected(urls.size(),0);
   if(owned)nextPages.swap(*owned);
   RetireLocked(retired);
   for(const auto &c:cache)RetirePayloadLocked(c.bytes);
   cache.clear();cacheBytes=0;RetiredBytesLocked();transferSeen19.clear();inflight19.clear();
   previousIndex.clear();
   if(retainPrevious&&!identity.empty()&&!pages.empty()){
    // Transfer ownership: no copy of the old URL list and no second
    // resident image cache. Rollback will be allocation-free for metadata.
    previousIndex.active=true;
    previousIndex.identity.swap(identity);previousIndex.referer.swap(referer);
    previousIndex.pages.swap(pages);previousIndex.pageIdentity.swap(pageIdentity);previousIndex.rejected.swap(rejectedDimensions);
   }
   identity.swap(next);referer.swap(nextRef);pages.swap(nextPages);pageIdentity.swap(nextIdentity);rejectedDimensions.swap(nextRejected);
  }else{
   // Same page index: no redundant URL/string copies. Generation still
   // changes, keeping previous transfer retirement/retry semantics.
   if(rejectedDimensions.size()!=pages.size()&&!network_buffer_guard::Allow(0,pages.size(),m3::policy::kMaxPages,false))return false;
   RetireLocked(retired);
   if(!retainPrevious)previousIndex.clear();
   rejectedDimensions.assign(pages.size(),0);
  }
  ++generation;
  observedCachePages=(int)cache.size();
  for(const auto &c:cache){observedCacheBytes+=c.bytes.size();cacheCapacity+=c.bytes.capacity();}
 }
 ReleaseRetired(retired);
 Service &s=service();
 const uint64_t locks=s.lockCount.exchange(0,std::memory_order_relaxed);
 const uint64_t waitTotal=s.lockWaitTotalUs.exchange(0,std::memory_order_relaxed);
 const uint64_t waitMax=s.lockWaitMaxUs.exchange(0,std::memory_order_relaxed);
 const uint64_t holdTotal=s.lockHoldTotalUs.exchange(0,std::memory_order_relaxed);
 const uint64_t holdMax=s.lockHoldMaxUs.exchange(0,std::memory_order_relaxed);
 const uint64_t contended=s.lockContended.exchange(0,std::memory_order_relaxed);
 audit19::httpf("lock_stats open_id=%llu count=%llu contended=%llu wait_total_us=%llu wait_max_us=%llu hold_total_us=%llu hold_max_us=%llu cache_payload=%lu cache_capacity=%lu cache_pages=%d\n",
   (unsigned long long)audit19::currentId(),(unsigned long long)locks,(unsigned long long)contended,
   (unsigned long long)waitTotal,(unsigned long long)waitMax,(unsigned long long)holdTotal,(unsigned long long)holdMax,
   (unsigned long)observedCacheBytes,(unsigned long)cacheCapacity,observedCachePages);
 // R08F2B: delta since the previous Prepare (not the cumulative total). The
 // previous summary used cumulative counters labelled with the *new* open id,
 // so consecutive summaries double-counted and the last operations were lost.
 const auto nm=manga_net::ReadDelta();
 audit19::httpf("net_summary open_id=%llu scope=since_prev req=%llu bytes=%llu new=%llu reused=%llu fail=%llu cancel=%llu retry=%llu redir=%llu timeout=%llu dedup_wait=%llu dedup_hit=%llu dns_ms=%llu tcp_ms=%llu tls_ms=%llu ttfb_ms=%llu xfer_ms=%llu total_ms=%llu parse_ms=%llu queue_ms=%llu\n",
   (unsigned long long)audit19::currentId(),(unsigned long long)nm.requests,(unsigned long long)nm.bytes,
   (unsigned long long)nm.newConns,(unsigned long long)nm.reusedConns,(unsigned long long)nm.failures,(unsigned long long)nm.cancels,(unsigned long long)nm.retries,
   (unsigned long long)nm.redirects,(unsigned long long)nm.timeouts,(unsigned long long)nm.dedupWaits,
   (unsigned long long)nm.dedupHits,(unsigned long long)nm.dnsMsTotal,(unsigned long long)nm.tcpMsTotal,
   (unsigned long long)nm.tlsMsTotal,(unsigned long long)nm.ttfbMsTotal,(unsigned long long)nm.transferMsTotal,
   (unsigned long long)nm.totalMsTotal,(unsigned long long)nm.parseMsTotal,(unsigned long long)nm.queueWaitMsTotal);
 audit19::memory("online_cache",-1,"online",(uint64_t)observedCacheBytes,observedCachePages,(uint64_t)cacheCapacity);
 return true;
}
bool Prepare(const std::string&file,const std::string&chapter,const std::vector<std::string>&urls,bool retainPrevious){
 return PrepareImpl(file,chapter,urls,nullptr,retainPrevious);
}
bool PrepareOwned(const std::string&file,const std::string&chapter,std::vector<std::string>&urls,bool retainPrevious){
 return PrepareImpl(file,chapter,urls,&urls,retainPrevious);
}
bool RollbackPreparedTransition(){
 std::list<Transfer19*> retired;PreviousIndex discarded;
 {
  Guard guard(&service().lock);
  if(!previousIndex.active)return false;
  RetireLocked(retired);
  for(const auto&c:cache)RetirePayloadLocked(c.bytes);
  cache.clear();cacheBytes=0;RetiredBytesLocked();transferSeen19.clear();inflight19.clear();
  identity.swap(previousIndex.identity);referer.swap(previousIndex.referer);
  pages.swap(previousIndex.pages);pageIdentity.swap(previousIndex.pageIdentity);rejectedDimensions.swap(previousIndex.rejected);
  ++generation;std::swap(discarded,previousIndex);
 }
 ReleaseRetired(retired);
 return true;
}
void CommitPreparedTransition(){
 PreviousIndex discarded;{Guard guard(&service().lock);std::swap(discarded,previousIndex);}
}
bool Index(const std::string &path,std::vector<CbzPageEntry> *entries,bool*memoryFailure){
 if(memoryFailure)*memoryFailure=false;
 Guard guard(&service().lock); if(!entries||path!=identity||pages.empty())return false;
 return online_page_index::Build(pages,referer,*entries,memoryFailure);
}
Connection::~Connection(){if(handle){curl_easy_cleanup(static_cast<CURL*>(handle));}}
static bool ReadSharedImpl(const CbzPageEntry &entry,SharedBytes *result,size_t max_bytes,const std::atomic<bool> *cancelFlag, Connection *connection,std::shared_ptr<const std::string>* stringResult){
 if(!result)return false;
 MainCancelState foreground(!cancelFlag&&connection&&connection->mainCancel?connection:nullptr);
 MainCancelState *main=foreground.connection?&foreground:nullptr;
 if(main)cancelFlag=&foreground.cancelled;
 result->reset();if(stringResult)stringResult->reset();
 if(entry.path.compare(0,8,"https://")!=0)return false; const uint32_t urlId=UrlHash(entry.path);
 unsigned gen=0; bool generationBound=false;
 bool cacheHit=false,cacheOversize=false;size_t cachedSize=0;
 size_t hitCacheBytes=0;int hitCachePages=0;
 Transfer19 *claimed=nullptr;
 InflightGuard inflight(&service().lock,0,urlId);
 bool missLogged=false;bool busyLogged=false;bool waitedInflight=false;
 bool allowAdopted=true;
 int spins=0;
 const uint64_t queueStartUs=NowUs();
 CacheBuffer hit;
 for(;;){
  for(;;){
   bool busy=false;
   const char *busyReason="adopted_claimed";
   cacheHit=false;cacheOversize=false;cachedSize=0;
   hitCacheBytes=0;hitCachePages=0;claimed=nullptr;hit=CacheBuffer();
   {
    Guard guard(&service().lock);
    if((cancelFlag&&cancelFlag->load(std::memory_order_acquire)) ||
       (generationBound&&gen!=generation) || entry.normalized_path!=referer ||
       !online_page_identity::Contains(pageIdentity,pages,entry.path,urlId))return false;
    gen=generation;generationBound=true;
    for(auto i=cache.begin();i!=cache.end();++i)if(i->url==entry.path){
     cacheHit=true;cachedSize=i->bytes.size();
     if(cachedSize>max_bytes){cacheOversize=true;break;}
     hit=i->bytes;
     cache.splice(cache.begin(),cache,i);hitCacheBytes=cacheBytes;hitCachePages=(int)cache.size();
     break;
    }
    if(!cacheHit&&DimensionsRejectedLocked(entry.path,urlId)){
     audit19::httpf("page19 open_id=%llu url_id=%08x reason=dimensions_cached\n",
       (unsigned long long)audit19::currentId(),urlId);
     return false;
    }
    if(!cacheHit&&allowAdopted){
     for(auto it=adopted19.begin();it!=adopted19.end();++it)if(!(*it)->retired&&(*it)->generation==gen&&(*it)->url==entry.path&&(*it)->referer==entry.normalized_path){
      if(!(*it)->claimed){(*it)->claimed=true;claimed=*it;}
      else busy=true;
      break;
     }
    }
    if(!cacheHit&&!claimed&&!busy){
     if(inflight19.count({gen,urlId})){
      busy=true;busyReason="inflight_dedup";waitedInflight=true;
     }else{
      inflight.gen=gen;inflight.acquire();
     }
    }
   }
   if(cacheHit||claimed||!busy)break;
   if(!missLogged){
    audit19::httpf("cache19 open_id=%llu url_id=%08x result=miss source=prediction\n",(unsigned long long)audit19::currentId(),urlId);
    missLogged=true;
   }
   if(!busyLogged){
    if(waitedInflight)manga_net::RecordDedupWait();
    audit19::httpf("transfer_wait open_id=%llu url_id=%08x reason=%s\n",(unsigned long long)audit19::currentId(),urlId,busyReason);
    busyLogged=true;
   }
   if((main&&main->poll())||(cancelFlag&&cancelFlag->load(std::memory_order_acquire)))return false;
   if(spins>=7500){
    audit19::httpf("transfer_wait_timeout open_id=%llu url_id=%08x\n",(unsigned long long)audit19::currentId(),urlId);
    return false;
   }
   ++spins;
   SleepTick();
  }
  if((cacheHit||!claimed)&&busyLogged){
   manga_net::RecordQueueWait(long((NowUs()-queueStartUs)/1000));
   busyLogged=false;
  }
  if(cacheHit){
   if(waitedInflight)manga_net::RecordDedupHit();
   if(cacheOversize){
    audit19::httpf("cache19 open_id=%llu url_id=%08x result=hit_rejected bytes=%lu limit=%lu cache_bytes=%lu cache_pages=%d\n",(unsigned long long)audit19::currentId(),urlId,(unsigned long)cachedSize,(unsigned long)max_bytes,(unsigned long)hitCacheBytes,hitCachePages);
    return false;
   }
   if(hit.vector)*result=std::move(hit.vector);
   else if(hit.string&&stringResult){
    // Immutable string remains cache-accounted and pinned across eviction.
    *stringResult=std::move(hit.string);
   }
   else if(hit.string){
    // The string is pinned across eviction. No full-size allocation under the lock.
    if(!network_buffer_guard::Allow(0,hit.string->size(),hit.string->size(),false)){
     audit19::allocFailure("cache_string_copy",hit.string->size(),"heap_budget");return false;
    }
    SharedBytes converted=std::make_shared<const std::vector<unsigned char>>(hit.string->begin(),hit.string->end());
    {Guard guard(&service().lock);
     if(gen!=generation||(cancelFlag&&cancelFlag->load(std::memory_order_acquire)))return false;
     for(auto i=cache.begin();i!=cache.end();++i)if(i->url==entry.path){
      if(i->bytes.string==hit.string && converted->capacity()<=i->bytes.capacity()){
       // Release our own old snapshot before testing whether other readers
       // pin that allocation. If conversion could exceed the cache budget,
       // keep the existing string and deliver this private vector only.
       hit.string.reset();
       const size_t old=i->bytes.capacity();
       const bool pinned=i->bytes.string.use_count()>1;
       const size_t projected=cacheBytes-old+RetiredBytesLocked()+reservedCacheBytes+converted->capacity()+(pinned?old:0);
       if(projected<=budget){RetirePayloadLocked(i->bytes);cacheBytes-=old;i->bytes=CacheBuffer(converted);cacheBytes+=i->bytes.capacity();}
      }
      break;
     }
     hitCacheBytes=cacheBytes;hitCachePages=(int)cache.size();
    }
    *result=std::move(converted);
   }else return false;
   audit19::httpf("cache19 open_id=%llu url_id=%08x result=hit bytes=%lu cache_bytes=%lu cache_pages=%d dedup=%d\n",(unsigned long long)audit19::currentId(),urlId,(unsigned long)cachedSize,(unsigned long)hitCacheBytes,hitCachePages,waitedInflight?1:0);
   return true;
  }
  if(claimed){
   audit19::httpf("transfer_reuse open_id=%llu url_id=%08x source=prediction state=claimed bytes=%lu\n",(unsigned long long)audit19::currentId(),urlId,(unsigned long)claimed->body.size());
   const bool adopted=FinishAdopted(claimed,entry,result,max_bytes,cancelFlag,main,stringResult);
   claimed=nullptr;
   if(adopted)return true;
   if(cancelFlag&&cancelFlag->load(std::memory_order_acquire))return false;
   {Guard guard(&service().lock);if(gen!=generation)return false;}
   // A speculative image may exceed 3 MiB. Allow one ordinary reader attempt.
   // Re-enter the cache/inflight19 acquisition loop so concurrent readers of
   // the same URL still wait for this network request instead of downloading
   // a second copy. Never claim another adopted transfer in this call.
   audit19::httpf("prediction_fallback open_id=%llu url_id=%08x\n",(unsigned long long)audit19::currentId(),urlId);
   result->reset();missLogged=true;busyLogged=false;spins=0;allowAdopted=false;
   continue;
  }
  break;
 }
 if(!missLogged)audit19::httpf("cache19 open_id=%llu url_id=%08x result=miss\n",(unsigned long long)audit19::currentId(),urlId);
 if(!InitNetwork())return false;
 const unsigned transferId=audit19::nextTransfer();
 std::vector<unsigned char> data;auto out=&data;
 Sink sink{out,std::min(max_bytes,m3::policy::kMaxResponseBytes),cancelFlag,main};
 Connection once;
 Connection &transport = connection ? *connection : once;
 if(!transport.handle)transport.handle=curl_easy_init();
 CURL *h=static_cast<CURL*>(transport.handle);
 if(!h){audit19::allocFailure("curl_connection",sizeof(void*),"curl_easy_init");return false;}
 auto configure=[&](){
  curl_easy_reset(h);
  curl_easy_setopt(h,CURLOPT_URL,entry.path.c_str());
  curl_easy_setopt(h,CURLOPT_REFERER,entry.normalized_path.c_str());
  curl_easy_setopt(h,CURLOPT_CAINFO,"romfs:/ca.pem");
  curl_easy_setopt(h,CURLOPT_PROTOCOLS_STR,"https");curl_easy_setopt(h,CURLOPT_REDIR_PROTOCOLS_STR,"https");
  curl_easy_setopt(h,CURLOPT_FOLLOWLOCATION,1L);curl_easy_setopt(h,CURLOPT_MAXREDIRS,4L);
  curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT,8L);
  curl_easy_setopt(h,CURLOPT_LOW_SPEED_LIMIT,1024L);curl_easy_setopt(h,CURLOPT_LOW_SPEED_TIME,10L);
  curl_easy_setopt(h,CURLOPT_TIMEOUT,45L);
  curl_easy_setopt(h,CURLOPT_DNS_CACHE_TIMEOUT,300L);
  if(transport.singleIdle)curl_easy_setopt(h,CURLOPT_MAXCONNECTS,1L);
  curl_easy_setopt(h,CURLOPT_BUFFERSIZE,65536L);
  curl_easy_setopt(h,CURLOPT_NOSIGNAL,1L);
  curl_easy_setopt(h,CURLOPT_XFERINFOFUNCTION,Progress);curl_easy_setopt(h,CURLOPT_XFERINFODATA,&sink);curl_easy_setopt(h,CURLOPT_NOPROGRESS,0L);
  curl_easy_setopt(h,CURLOPT_IPRESOLVE,CURL_IPRESOLVE_V4);
  curl_easy_setopt(h,CURLOPT_USERAGENT,"Manga3DS/0.2.0-R08F-FINAL (manga-cli)");
  curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,Receive);curl_easy_setopt(h,CURLOPT_WRITEDATA,&sink);
  AttachShare(h);
 };
 configure();
 bool duplicate=false;
 {Guard guard(&service().lock);if(!transferSeen19.insert(urlId).second)duplicate=true;}
 audit19::httpf("transfer_start open_id=%llu url_id=%08x provider=%c operation=page source=network duplicate=%d\n",(unsigned long long)audit19::currentId(),urlId,m3::providerLog(entry.normalized_path),duplicate?1:0);
 CURLcode rc=curl_easy_perform(h);
 int retried=0;
 const bool transient=(rc==CURLE_COULDNT_RESOLVE_HOST||rc==CURLE_COULDNT_CONNECT||
   rc==CURLE_OPERATION_TIMEDOUT||rc==CURLE_SSL_CONNECT_ERROR||
   rc==CURLE_GOT_NOTHING||rc==CURLE_SEND_ERROR||rc==CURLE_RECV_ERROR);
 if(transient && out->empty() && !(cancelFlag&&cancelFlag->load(std::memory_order_acquire))){
  if(!WaitRetryBackoff(cancelFlag,main))rc=CURLE_ABORTED_BY_CALLBACK;
  else {
   audit19::httpf("transfer_retry open_id=%llu url_id=%08x curl=%d\n",
     (unsigned long long)audit19::currentId(),urlId,(int)rc);
   configure();
   rc=curl_easy_perform(h);
   retried=1;
  }
 }
 long status=0;curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&status);
 if(rc==CURLE_OK&&(status==403||status==404||status==410))InvalidateIndex(entry.normalized_path);
 double dns=0,tcp=0,tls=0,first=0,total=0;long connections=0,redirects=0;
 curl_easy_getinfo(h,CURLINFO_NAMELOOKUP_TIME,&dns);
 curl_easy_getinfo(h,CURLINFO_CONNECT_TIME,&tcp);
 curl_easy_getinfo(h,CURLINFO_APPCONNECT_TIME,&tls);
 curl_easy_getinfo(h,CURLINFO_STARTTRANSFER_TIME,&first);
 curl_easy_getinfo(h,CURLINFO_TOTAL_TIME,&total);
 curl_easy_getinfo(h,CURLINFO_NUM_CONNECTS,&connections);
 curl_easy_getinfo(h,CURLINFO_REDIRECT_COUNT,&redirects);
 curl_easy_reset(h);
 manga_net::RecordHttp((uint64_t)out->size(),connections,redirects,
   rc==CURLE_OPERATION_TIMEDOUT,retried!=0,
   long(dns*1000),long(tcp*1000),long(tls*1000),long(first*1000),long(total*1000),
   rc==CURLE_OK&&status==200,rc==CURLE_ABORTED_BY_CALLBACK);
 const long xferMs=(total>first&&first>0)?long((total-first)*1000):0;
 audit19::httpf("transfer19 open_id=%llu url_id=%08x provider=%c operation=page source=network transfer_id=%u status=%ld curl=%d bytes=%lu dns_ms=%ld connect_ms=%ld tls_ms=%ld first_ms=%ld xfer_ms=%ld total_ms=%ld new=%ld redir=%ld duplicate=%d retry=%d\n",
   (unsigned long long)audit19::currentId(),urlId,m3::providerLog(entry.normalized_path),transferId,status,(int)rc,(unsigned long)out->size(),
   long(dns*1000),long(tcp*1000),long(tls*1000),long(first*1000),xferMs,long(total*1000),connections,redirects,duplicate?1:0,retried);
 int w=0,hgt=0;
 bool image=rc==CURLE_OK&&status==200&&!out->empty()&&PageImageInfo(out->data(),out->size(),w,hgt);
 bool ok=image&&m3::policy::ValidOnlinePageSource(out->data(),out->size(),w,hgt);
 if(!ok){
  char signature[25]={};
  for(size_t i=0;i<std::min<size_t>(12,out->size());++i)snprintf(signature+2*i,3,"%02x",(unsigned)(*out)[i]);
  audit19::httpf("page19 open_id=%llu url_id=%08x curl=%d status=%ld bytes=%lu reason=%s w=%d h=%d sig=%s source=network\n",
    (unsigned long long)audit19::currentId(),urlId,(int)rc,status,(unsigned long)out->size(),
    rc==CURLE_ABORTED_BY_CALLBACK?"cancel":rc!=CURLE_OK?"transfer":status!=200?"http":image?"dimensions":"format",w,hgt,signature);
  {Guard guard(&service().lock);transferSeen19.erase(urlId);if(image)RejectDimensionsLocked(gen,entry.path);}
  std::vector<unsigned char>().swap(*out);
 }
 else {
  bool stored=false;size_t cachedTotal=0;int cachedPages=0;SharedBytes payload;
  const size_t received=data.size();
  bool genOk=StoreReceived(gen,entry.path,data,payload,cancelFlag,stored,cachedTotal,cachedPages);
  if(!genOk){
   audit19::httpf("page19 open_id=%llu url_id=%08x status=%ld curl=%d bytes=%lu reason=generation source=network\n",
     (unsigned long long)audit19::currentId(),urlId,status,(int)rc,(unsigned long)received);
   {Guard guard(&service().lock);transferSeen19.erase(urlId);}
   out->clear();return false;
  }
  *result=std::move(payload);
  if(!stored){
   audit19::httpf("cache19 open_id=%llu url_id=%08x result=cache_rejected reason=size bytes=%lu cache_bytes=%lu cache_pages=%d\n",(unsigned long long)audit19::currentId(),urlId,(unsigned long)received,(unsigned long)cachedTotal,cachedPages);
   return ok;
  }
  audit19::httpf("cache19 open_id=%llu url_id=%08x result=store bytes=%lu cache_bytes=%lu cache_pages=%d\n",(unsigned long long)audit19::currentId(),urlId,(unsigned long)received,(unsigned long)cachedTotal,cachedPages);
 }
 return ok;
}
bool ReadShared(const CbzPageEntry &entry,SharedBytes *result,size_t max_bytes,const std::atomic<bool> *cancelFlag,Connection *connection){
 return ReadSharedImpl(entry,result,max_bytes,cancelFlag,connection,nullptr);
}
namespace {
bool ReadEncodedImpl(const CbzPageEntry &entry,EncodedBytes *out,size_t cap,const std::atomic<bool>*cancel,Connection *connection){
 return out&&ReadSharedImpl(entry,&out->vec,cap,cancel,connection,&out->text);
}
struct InstallEncodedRead { InstallEncodedRead(){encodedReadHook()=&ReadEncodedImpl;} };
static const InstallEncodedRead installEncodedRead;
}
bool Read(const CbzPageEntry &entry,std::vector<unsigned char> *out,size_t max_bytes,const std::atomic<bool> *cancelFlag, Connection *connection){
 if(!out)return false;
 out->clear();SharedBytes payload;
 if(!ReadShared(entry,&payload,max_bytes,cancelFlag,connection))return false;
 if(!network_buffer_guard::Allow(out->capacity(),payload->size(),max_bytes,false))return false;
 out->assign(payload->begin(),payload->end());return true;
}

bool Prime15(const std::string &chapter,const std::string &url,std::string data){
 if(data.empty()||data.size()>3u*1024u*1024u||url.compare(0,8,"https://")!=0)return false;
 int w=0,h=0;
 if(!PageImageInfo(data,w,h)||!m3::policy::ValidOnlinePageSource(reinterpret_cast<const unsigned char*>(data.data()),data.size(),w,h))return false;
 const size_t size=data.size();
 const size_t charge=data.capacity();
 Guard guard(&service().lock);
 if(chapter!=referer||!online_page_identity::Contains(pageIdentity,pages,url,UrlHash(url)))return false;
 for(const auto &item:cache)if(item.url==url)return true;
 if(charge>budget/2 || cacheBytes+RetiredBytesLocked()+reservedCacheBytes+charge>budget || cache.size()>=maxPages){
  audit19::httpf("cache19 open_id=%llu url_id=%08x result=prime_rejected bytes=%lu capacity=%lu reason=%s cache_bytes=%lu cache_pages=%d\n",
    (unsigned long long)audit19::currentId(),UrlHash(url),(unsigned long)size,(unsigned long)charge,
    cache.size()>=maxPages?"pages":"budget",(unsigned long)cacheBytes,(int)cache.size());
  return false;
 }
 cache.push_front(Cached{url,CacheBuffer(std::move(data))});
 cacheBytes+=charge;return true;
}
bool CachedPage(const CbzPageEntry &entry){
 Guard guard(&service().lock);if(entry.normalized_path!=referer)return false;for(const auto &c:cache)if(c.url==entry.path)return true;return false;
}
}
