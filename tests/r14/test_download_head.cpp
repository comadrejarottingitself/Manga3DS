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
 baseUrl=argv[1];deviceNew3DS=atoi(argv[2])!=0;string route=argv[3];
 assert(curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK);manga_online::InitShare();
 assert(mkdir("book",0777)==0);Network net;download_pipeline::QueueMultiPool pool;
 cancelAt=osGetTime()+(route=="cancel"?350:3000);uint64_t t0=osGetTime();
 auto r=run(net,route,&pool);cancelAt=0;
 printf("route=%s new=%d ok=%d cancel=%d pages=%d written=%d retries=%d elapsed=%llu ram=%llu fail=%s\n",route.c_str(),deviceNew3DS,r.ok,r.cancelled,r.pages,r.writtenPages,r.retries,(unsigned long long)(osGetTime()-t0),(unsigned long long)r.ramPeakKiB,r.failStage);
 assert(access("download.part",F_OK)!=0);assert(exists(route+".cbz")==r.ok);
 pool.Reset();releaseDownloadWriterBuffer();manga_online::CloseShare();curl_global_cleanup();
 return r.ok?0:r.cancelled?2:3;
}
