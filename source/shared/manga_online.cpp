#include "manga_online.h"
#include "manga_net_metrics.h"
#include "manga_policy.h"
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
 u32 *mem = nullptr; bool ready = false; LightLock lock,logLock,shareLock;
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
struct Cached { std::string url; std::string bytes; };
std::list<Cached> cache;
size_t cacheBytes=0; unsigned generation=0;
// Exact page URL identity, scoped to this Prepare generation. A fresh open
// permits retry if the provider replaced the image. Bounded by pages.size().
std::vector<unsigned char> rejectedDimensions;
void RejectDimensionsLocked(unsigned gen,const std::string &url){
 if(gen!=generation)return;
 for(size_t i=0;i<pages.size();++i)if(pages[i]==url)rejectedDimensions[i]=1;
}
bool DimensionsRejectedLocked(const std::string &url){
 for(size_t i=0;i<pages.size();++i)if(rejectedDimensions[i]&&pages[i]==url)return true;
 return false;
}
const size_t budget=12u*1024u*1024u;
const size_t maxPages=12;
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

struct Sink { std::vector<unsigned char> *bytes; size_t cap; const std::atomic<bool> *cancelFlag; };
int Progress(void* opaque,curl_off_t,curl_off_t,curl_off_t,curl_off_t){const auto flag=static_cast<Sink*>(opaque)->cancelFlag;return flag && flag->load(std::memory_order_acquire); }
size_t Receive(char *data,size_t size,size_t n,void *opaque) {
 Sink &s=*static_cast<Sink*>(opaque);
 if (!size || !n) return 0;
 if (s.bytes->size()>s.cap || n>(s.cap-s.bytes->size())/size) return 0;
 size_t count=size*n; const unsigned char *p=reinterpret_cast<unsigned char*>(data);
 const size_t needed=s.bytes->size()+count;
 if(needed>s.bytes->capacity())s.bytes->reserve(std::min(s.cap,std::max(needed,s.bytes->capacity()*2)));
 s.bytes->insert(s.bytes->end(),p,p+count); return count;
}
uint32_t UrlHash(const std::string &url){
 uint32_t hash=2166136261u;
 for(unsigned char c:url)hash=(hash^c)*16777619u;
 return hash;
}
bool PageImageInfo(const unsigned char *d,size_t size,int &w,int &h){
 if(m3::isWebp(d,size))return m3::webpInfo(d,size,&w,&h);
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
 t->body.append(ptr,size*n);return size*n;
}
// Cache budget counts capacity, not only payload: capacity is the memory the
// cache actually keeps alive across moves.
bool StoreCacheLocked(const std::string &url,const std::vector<unsigned char> &bytes){
 if(bytes.size()>budget/2)return false;
 for(auto i=cache.begin();i!=cache.end();++i)if(i->url==url){cacheBytes-=i->bytes.capacity();cache.erase(i);break;}
 std::string copy(reinterpret_cast<const char*>(bytes.data()),bytes.size());
 const size_t charge=copy.capacity();
 while(!cache.empty()&&(cache.size()>=maxPages||cacheBytes+charge>budget)){cacheBytes-=cache.back().bytes.capacity();cache.pop_back();}
 cache.push_front(Cached{url,std::move(copy)});cacheBytes+=charge;
 return true;
}
// Takes ownership of bytes; no intermediate buffer copy.
bool StoreCacheMoveLocked(const std::string &url,std::string &&bytes){
 if(bytes.size()>budget/2||bytes.capacity()>budget/2)return false;
 for(auto i=cache.begin();i!=cache.end();++i)if(i->url==url){cacheBytes-=i->bytes.capacity();cache.erase(i);break;}
 const size_t charge=bytes.capacity();
 while(!cache.empty()&&(cache.size()>=maxPages||cacheBytes+charge>budget)){cacheBytes-=cache.back().bytes.capacity();cache.pop_back();}
 cache.push_front(Cached{url,std::move(bytes)});
 cacheBytes+=charge;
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
  if(src.referer!=referer||std::find(pages.begin(),pages.end(),src.url)==pages.end())return false;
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
void DropImpl(){
 std::list<Transfer19*> retired;
 {
  Guard guard(&service().lock);
  for(auto it=adopted19.begin();it!=adopted19.end();){
   auto current=it++;
   if(!(*current)->claimed)retired.splice(retired.end(),adopted19,current);
  }
 }
 for(auto t:retired){
  audit19::prediction("release_transfer",-1,UrlHash(t->url),"stale");
  DetachTransfer(t);delete t;
 }
}
void InstallHook(){ adoptHook()=&AdoptHookImpl;warmHook()=&WarmImpl;releaseHook()=&DropImpl; }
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
bool FinishAdopted(Transfer19 *t,const CbzPageEntry &entry,std::vector<unsigned char> *out,size_t max_bytes,const std::atomic<bool> *cancelFlag){
 OwnedTransfer owned(t);
 const uint32_t urlId=UrlHash(entry.path);
 const size_t initial=t->body.size();
 CURLcode rc=CURLE_OK;bool done=false;
 // Keep the original libcurl deadline. A busy socket can wake hundreds
 // of times in a fraction of a second, so iterations are not a timer.
 while(!done){
  if(cancelFlag&&cancelFlag->load(std::memory_order_acquire)){
   // No curl call is executing. A replacement reader may reclaim this same
   // multi and prefix. Menu, shutdown and generation changes retire it.
   Guard guard(&service().lock);
   if(t->generation==generation && osGetTime()-t->started<15000){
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
 // Reuse the received body instead of copying it through a temporary vector.
 std::string body;
 body.swap(t->body);
 bool genOk=false,stored=false;size_t cachedTotal=0;int cachedPages=0;
 {
  Guard guard(&service().lock);
  if(t->generation==generation){
   genOk=true;
   out->assign(body.begin(),body.end());
   stored=StoreCacheMoveLocked(entry.path,std::move(body));
   cachedTotal=cacheBytes;cachedPages=(int)cache.size();
  }
 }
 if(!genOk){
  audit19::httpf("page19 open_id=%llu url_id=%08x status=%ld curl=%d bytes=%lu reason=generation source=prediction_reuse\n",
    (unsigned long long)audit19::currentId(),urlId,status,(int)CURLE_OK,(unsigned long)body.size());
  return false;
 }
 if(!stored){
  audit19::httpf("cache19 open_id=%llu url_id=%08x result=cache_rejected reason=size source=prediction_reuse bytes=%lu cache_bytes=%lu cache_pages=%d\n",
    (unsigned long long)audit19::currentId(),urlId,(unsigned long)out->size(),(unsigned long)cachedTotal,cachedPages);
  return true;
 }
 audit19::httpf("cache19 open_id=%llu url_id=%08x result=store source=prediction_reuse bytes=%lu cache_bytes=%lu cache_pages=%d\n",
   (unsigned long long)audit19::currentId(),urlId,(unsigned long)out->size(),(unsigned long)cachedTotal,cachedPages);
 return true;
}
}
const char *Folder(){return "manga-online:";}
bool IsVirtual(const std::string &p){return p.compare(0,14,"manga-online:/")==0;}
bool InitNetwork(){
 InstallHook();DropImpl();
 Service &s=service(); Guard guard(&s.lock); if(s.ready)return true;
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
void Prepare(const std::string &file,const std::string &chapter,const std::vector<std::string> &urls){
 InstallHook();DropImpl();
 size_t observedCacheBytes=0,cacheCapacity=0;int observedCachePages=0;
 {
  Guard guard(&service().lock);
  const std::string next=std::string(Folder())+"/"+file;
  if(identity!=next || referer!=chapter || pages!=urls){
   cache.clear();cacheBytes=0;transferSeen19.clear();inflight19.clear();
  }
  identity=next;referer=chapter;pages=urls;++generation;rejectedDimensions.assign(pages.size(),0);
  observedCachePages=(int)cache.size();
  for(const auto &c:cache){observedCacheBytes+=c.bytes.size();cacheCapacity+=c.bytes.capacity();}
 }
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
}
bool Index(const std::string &path,std::vector<CbzPageEntry> *entries){
 Guard guard(&service().lock); if(!entries||path!=identity||pages.empty())return false;
 entries->clear();entries->reserve(pages.size());
 for(const auto &url:pages){CbzPageEntry e;e.path=url;e.normalized_path=referer;entries->push_back(e);}return true;
}
Connection::~Connection(){if(handle){curl_easy_cleanup(static_cast<CURL*>(handle));}}
bool Read(const CbzPageEntry &entry,std::vector<unsigned char> *out,size_t max_bytes,const std::atomic<bool> *cancelFlag, Connection *connection){
 if(!out||entry.path.compare(0,8,"https://")!=0)return false;
 out->clear(); const uint32_t urlId=UrlHash(entry.path);
 unsigned gen=0;
 bool cacheHit=false,cacheOversize=false;size_t cachedSize=0;
 size_t hitCacheBytes=0;int hitCachePages=0;
 Transfer19 *claimed=nullptr;
 InflightGuard inflight(&service().lock,0,urlId);
 bool missLogged=false;bool busyLogged=false;bool waitedInflight=false;
 bool allowAdopted=true;
 int spins=0;
 const uint64_t queueStartUs=NowUs();
 for(;;){
  for(;;){
   bool busy=false;
   const char *busyReason="adopted_claimed";
   cacheHit=false;cacheOversize=false;cachedSize=0;
   hitCacheBytes=0;hitCachePages=0;claimed=nullptr;
   {
    Guard guard(&service().lock);
    gen=generation;
    for(auto i=cache.begin();i!=cache.end();++i)if(i->url==entry.path){
     cacheHit=true;cachedSize=i->bytes.size();
     if(cachedSize>max_bytes){cacheOversize=true;break;}
     out->assign(i->bytes.begin(),i->bytes.end());
     cache.splice(cache.begin(),cache,i);hitCacheBytes=cacheBytes;hitCachePages=(int)cache.size();
     break;
    }
    if(!cacheHit&&DimensionsRejectedLocked(entry.path)){
     audit19::httpf("page19 open_id=%llu url_id=%08x reason=dimensions_cached\n",
       (unsigned long long)audit19::currentId(),urlId);
     return false;
    }
    if(!cacheHit&&allowAdopted){
     for(auto it=adopted19.begin();it!=adopted19.end();++it)if((*it)->generation==gen&&(*it)->url==entry.path&&(*it)->referer==entry.normalized_path){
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
   if(cancelFlag&&cancelFlag->load(std::memory_order_acquire))return false;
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
   audit19::httpf("cache19 open_id=%llu url_id=%08x result=hit bytes=%lu cache_bytes=%lu cache_pages=%d dedup=%d\n",(unsigned long long)audit19::currentId(),urlId,(unsigned long)cachedSize,(unsigned long)hitCacheBytes,hitCachePages,waitedInflight?1:0);
   return true;
  }
  if(claimed){
   audit19::httpf("transfer_reuse open_id=%llu url_id=%08x source=prediction state=claimed bytes=%lu\n",(unsigned long long)audit19::currentId(),urlId,(unsigned long)claimed->body.size());
   const bool adopted=FinishAdopted(claimed,entry,out,max_bytes,cancelFlag);
   claimed=nullptr;
   if(adopted)return true;
   if(cancelFlag&&cancelFlag->load(std::memory_order_acquire))return false;
   {Guard guard(&service().lock);if(gen!=generation)return false;}
   // A speculative image may exceed 3 MiB. Allow one ordinary reader attempt.
   // Re-enter the cache/inflight19 acquisition loop so concurrent readers of
   // the same URL still wait for this network request instead of downloading
   // a second copy. Never claim another adopted transfer in this call.
   audit19::httpf("prediction_fallback open_id=%llu url_id=%08x\n",(unsigned long long)audit19::currentId(),urlId);
   out->clear();missLogged=true;busyLogged=false;spins=0;allowAdopted=false;
   continue;
  }
  break;
 }
 if(!missLogged)audit19::httpf("cache19 open_id=%llu url_id=%08x result=miss\n",(unsigned long long)audit19::currentId(),urlId);
 if(!InitNetwork())return false;
 const unsigned transferId=audit19::nextTransfer();
 Sink sink{out,std::min(max_bytes,m3::policy::kMaxResponseBytes),cancelFlag};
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
  audit19::httpf("transfer_retry open_id=%llu url_id=%08x curl=%d\n",
    (unsigned long long)audit19::currentId(),urlId,(int)rc);
  svcSleepThread(150000000LL);
  configure();
  rc=curl_easy_perform(h);
  retried=1;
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
  bool genOk=false,stored=false;
  size_t cachedTotal=0;int cachedPages=0;
  {Guard guard(&service().lock);if(gen==generation){genOk=true;stored=StoreCacheLocked(entry.path,*out);cachedTotal=cacheBytes;cachedPages=(int)cache.size();}}
  if(!genOk){
   audit19::httpf("page19 open_id=%llu url_id=%08x status=%ld curl=%d bytes=%lu reason=generation source=network\n",
     (unsigned long long)audit19::currentId(),urlId,status,(int)rc,(unsigned long)out->size());
   {Guard guard(&service().lock);transferSeen19.erase(urlId);}
   out->clear();return false;
  }
  if(!stored){
   audit19::httpf("cache19 open_id=%llu url_id=%08x result=cache_rejected reason=size bytes=%lu cache_bytes=%lu cache_pages=%d\n",(unsigned long long)audit19::currentId(),urlId,(unsigned long)out->size(),(unsigned long)cachedTotal,cachedPages);
   return ok;
  }
  audit19::httpf("cache19 open_id=%llu url_id=%08x result=store bytes=%lu cache_bytes=%lu cache_pages=%d\n",(unsigned long long)audit19::currentId(),urlId,(unsigned long)out->size(),(unsigned long)cachedTotal,cachedPages);
 }
 return ok;
}
bool Prime15(const std::string &chapter,const std::string &url,std::string data){
 if(data.empty()||data.size()>3u*1024u*1024u||url.compare(0,8,"https://")!=0)return false;
 int w=0,h=0;
 if(!PageImageInfo(data,w,h)||!m3::policy::ValidOnlinePageSource(reinterpret_cast<const unsigned char*>(data.data()),data.size(),w,h))return false;
 const size_t size=data.size();
 const size_t charge=data.capacity();
 Guard guard(&service().lock);
 if(chapter!=referer||std::find(pages.begin(),pages.end(),url)==pages.end())return false;
 for(const auto &item:cache)if(item.url==url)return true;
 if(charge>budget/2 || cacheBytes+charge>budget || cache.size()>=maxPages){
  audit19::httpf("cache19 open_id=%llu url_id=%08x result=prime_rejected bytes=%lu capacity=%lu reason=%s cache_bytes=%lu cache_pages=%d\n",
    (unsigned long long)audit19::currentId(),UrlHash(url),(unsigned long)size,(unsigned long)charge,
    cache.size()>=maxPages?"pages":"budget",(unsigned long)cacheBytes,(int)cache.size());
  return false;
 }
 cache.push_front(Cached{url,std::move(data)});
 cacheBytes+=charge;return true;
}
bool CachedPage(const CbzPageEntry &entry){
 Guard guard(&service().lock);for(const auto &c:cache)if(c.url==entry.path)return true;return false;
}
}
