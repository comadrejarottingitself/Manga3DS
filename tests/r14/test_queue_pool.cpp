#include "manga_parse.h"
#include "manga_policy.h"
#include "manga_image_probe.h"
#include "shared/multidownload_utils.h"
#include "shared/download_pipeline.h"
#include "shared/download_metrics.h"
#include "shared/download_queue_pool.h"
#include <cassert>
#include <chrono>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>
#include <curl/curl.h>
using namespace m3;
using namespace std;
using s64=int64_t;
static bool deviceNew3DS=false, cancel=false, stop=false;
static string err,baseUrl;
static uint64_t cancelAt=0;
namespace paths { string GetBookDir(){return "book";} }
static string path(string n){return n;}
static string tr(const string&s){return s;}
static uint64_t osGetTime(){return chrono::duration_cast<chrono::milliseconds>(chrono::steady_clock::now().time_since_epoch()).count();}
static void svcSleepThread(s64 ns){this_thread::sleep_for(chrono::nanoseconds(ns));}
static bool pollDownloadCancel(){ return cancelAt&&osGetTime()>=cancelAt; }
static bool exists(string f){return access(("book/"+f).c_str(),F_OK)==0;}
static bool downloadCompleteFile(const string&f){return exists(f);}
template<class... A>static void display(const char*, initializer_list<int>, A&&...){}
static List pageUrls(const string&chapter,bool fresh){
 const string slug=chapter.substr(chapter.find_last_of('/')+1);
 List urls;
 for(int p=0;p<5;++p){
  string route=slug;
  if(slug=="recover"&&!fresh)route="stale";
  urls.push_back(baseUrl+"/"+route+"/"+to_string(p));
 }
 return urls;
}
static bool loadPageIndex05(const string&,const string&chapter,List&urls,int){
 urls=pageUrls(chapter,false);return true;
}
struct Network{
 bool ready=true;
 bool init(){return ready;}
 bool get(const string&chapter,string& html,const string&,void*,long,uint64_t,char){html=chapter;return true;}
};
static List fetchPages(Network&,const string&chapter,const string&){return pageUrls(chapter,true);}
static size_t receive(char*ptr,size_t size,size_t n,void*data){
 string&s=*(string*)data;if(!policy::WithinResponseLimit(s,size,n,policy::kMaxResponseBytes))return 0;
 size_t bytes=size*n;s.append(ptr,bytes);return bytes;
}
namespace manga_online {
 // Match existing production sharing scope: DNS and SSL sessions only,
 // explicitly NOT CURL_LOCK_DATA_CONNECT or cookies.
 CURLSH* share=nullptr;
 static std::recursive_mutex locks[CURL_LOCK_DATA_LAST];
 void lock(CURL*,curl_lock_data data,curl_lock_access,void*){locks[data].lock();}
 void unlock(CURL*,curl_lock_data data,void*){locks[data].unlock();}
 void AttachShare(CURL*h){assert(curl_easy_setopt(h,CURLOPT_SHARE,share)==CURLE_OK);}
 void InitShare(){
  share=curl_share_init();assert(share);
  assert(curl_share_setopt(share,CURLSHOPT_LOCKFUNC,lock)==CURLSHE_OK);
  assert(curl_share_setopt(share,CURLSHOPT_UNLOCKFUNC,unlock)==CURLSHE_OK);
  assert(curl_share_setopt(share,CURLSHOPT_SHARE,CURL_LOCK_DATA_DNS)==CURLSHE_OK);
  assert(curl_share_setopt(share,CURLSHOPT_SHARE,CURL_LOCK_DATA_SSL_SESSION)==CURLSHE_OK);
 }
 void CloseShare(){assert(curl_share_cleanup(share)==CURLSHE_OK);share=nullptr;}
}
namespace manga_net { template<typename... T> void RecordHttp(T... ){} }
namespace audit19 {
 bool logging23(){return false;}
 uint32_t urlId(const string&){return 1;}
 template<typename...T> void httpf(const char*,T...){}
}
#include "types.inc"
static void downloadManagerFrame(DownloadProgressInfo&,const string&,int,int,size_t,int){}
#include "production.inc"
static DownloadResult run(Network&net,string name,download_pipeline::QueueMultiPool*pool){
 string chapter="https://mangapill.com/chapters/7-1/"+name;
 DownloadProgressInfo info;info.chapterTotal=8;info.chapterIndex=1;
 #ifdef BASELINE
 (void)pool;
 auto r=downloadImpl(net,chapter,name+".cbz",&info,"https://mangapill.com/manga/7/fixture");
 #else
 auto r=downloadImpl(net,chapter,name+".cbz",&info,"https://mangapill.com/manga/7/fixture",pool);
 #endif
 return r;
}
int main(int argc,char**argv){
 assert(argc==4);setvbuf(stdout,nullptr,_IONBF,0);
 baseUrl=argv[1];deviceNew3DS=atoi(argv[2])!=0;
 bool pooled=atoi(argv[3])!=0;
 assert(curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK);manga_online::InitShare();
 assert(mkdir("book",0777)==0);
 Network net;
 download_pipeline::QueueMultiPool queue;
 const int cap=deviceNew3DS?2:1;
 auto*pool=pooled?&queue:nullptr;
 int fresh=0,reused=0;
 auto t=osGetTime();
 for(int i=0;i<8;i++){
  auto r=run(net,"chapter"+to_string(i),pool);
  if(!(r.ok&&r.pages==5&&r.writtenPages==5&&r.seeks==0&&r.usedPipeline==deviceNew3DS))fprintf(stderr,"chapter %d result ok=%d pages=%d written=%d seek=%u cap=%d fail=%s errno=%d err=%s\n",i,r.ok,r.pages,r.writtenPages,r.seeks,r.inFlight,r.failStage,r.failErrno,err.c_str());
  assert(r.ok&&r.pages==5&&r.writtenPages==5&&r.seeks==0&&r.usedPipeline==deviceNew3DS);
  #ifndef BASELINE
  assert(r.inFlight==cap);
  #endif
  fresh+=r.newConns;reused+=r.reusedConns;
 }
 auto elapsed=osGetTime()-t;
 printf("cap=%d pooled=%d chunks=8 pages=40 new_conn=%d reused=%d ms=%llu\n",cap,pooled,fresh,reused,(unsigned long long)elapsed);
 assert(fresh+reused==40);
 #ifndef BASELINE
 if(pooled)assert(fresh==cap);else assert(fresh==cap*8);
 #else
 assert(fresh==cap*8);
 #endif
 assert(access("download.part",F_OK)!=0);
 // Errors must not publish incomplete archives. A follow-up must reconnect;
 // cached 404 and invalid body provoke the production fresh-index retry.
 auto bad=run(net,"bad",pool);assert(!bad.ok&&!exists("bad.cbz")&&access("download.part",F_OK)!=0);
 auto postbad=run(net,"afterbad",pool);assert(postbad.ok&&postbad.newConns==cap);
 auto recover=run(net,"recover",pool);assert(recover.ok&&recover.writtenPages==5&&recover.newConns==cap);
 cancel=false;cancelAt=osGetTime()+30;
 auto cancelled=run(net,"slow",pool);
 cancelAt=0;
 assert(cancelled.cancelled&&!cancelled.ok&&!exists("slow.cbz")&&access("download.part",F_OK)!=0);
 auto postcancel=run(net,"aftercancel",pool);assert(postcancel.ok&&postcancel.newConns==cap);
 net.ready=false;
 auto noinit=run(net,"noinit",pool);
 assert(!noinit.ok&&noinit.transient&&string(noinit.failStage)=="net_init"&&!exists("noinit.cbz"));
 net.ready=true;
 auto postinit=run(net,"afterinit",pool);assert(postinit.ok&&postinit.newConns==cap);
 auto retry=run(net,"retry",pool);assert(retry.ok&&retry.retries==1&&retry.writtenPages==5);
 queue.Reset();queue.Reset();
 auto newqueue=run(net,"newqueue",pool);assert(newqueue.ok&&newqueue.newConns==cap);
 queue.Reset();assert(queue.Acquire(3)==nullptr);
 releaseDownloadWriterBuffer();
 manga_online::CloseShare();curl_global_cleanup();
 puts("PASS verified archives, failures, stale-url retry, cancel, queue reset");
}
