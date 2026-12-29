// Loopback-only benchmark: same libcurl multi scheduling rule and actual
// ChapterCommitSession, real generated images. Old forced wait vs new helper.
#include <curl/curl.h>
#include "shared/download_pipeline.h"
#include "manga_image_probe.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <chrono>
#include <thread>
#include <algorithm>
using namespace download_pipeline;
static uint64_t nowMs(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static size_t receive(char* data,size_t n,size_t count,void* arg){
 auto &out=*static_cast<std::string*>(arg);
 if(n&&count>SIZE_MAX/n)return 0;
 size_t size=n*count;
 if(size>8*1024*1024-out.size())return 0;
 out.append(data,size);return size;
}
struct Slot{CURL*h=nullptr;int idx=-1;std::string bytes,url;};
int main(int argc,char**argv){
 assert(argc==5);int port=std::atoi(argv[1]);int conns=std::atoi(argv[2]);bool newPolicy=std::atoi(argv[3])!=0;
 assert(port>0&&port<65536&&(conns==1||conns==2));
 const int pages=24;const auto pc=PipelineConfig::ForDevice(conns==2);std::string path=argv[4];
 ChapterCommitSession sc;ChapterCommitSession::Config c;
 c.expectedPages=pages;c.writeBufferBytes=pc.writeBufferBytes;c.maxReadyPages=pc.maxReadyPages;c.maxBufferedBytes=pc.maxBufferedBytes;c.useWriterThread=pc.useWriterThread;c.clockMs=nowMs;
 assert(sc.Begin(path+".part",c));
 auto &q=sc.Queue();std::vector<uint8_t> launched(pages,0);
 assert(curl_global_init(CURL_GLOBAL_DEFAULT)==0);auto*m=curl_multi_init();assert(m);
 curl_multi_setopt(m,CURLMOPT_MAXCONNECTS,conns+1L);curl_multi_setopt(m,CURLMOPT_MAX_HOST_CONNECTIONS,(long)conns);
 std::vector<Slot> slots(conns);
 for(auto &s:slots){s.h=curl_easy_init();assert(s.h);curl_easy_setopt(s.h,CURLOPT_PROTOCOLS_STR,"http");curl_easy_setopt(s.h,CURLOPT_PROXY,"");curl_easy_setopt(s.h,CURLOPT_TIMEOUT_MS,5000L);curl_easy_setopt(s.h,CURLOPT_WRITEFUNCTION,receive);curl_easy_setopt(s.h,CURLOPT_WRITEDATA,&s.bytes);curl_easy_setopt(s.h,CURLOPT_TCP_NODELAY,1L);}
 auto find=[&](){int next=q.NextIndex();for(int i=next;i<pages;++i){if(launched[i])continue;if(!sc.HeldEmpty()&&i!=next)return -1;return i;}return -1;};
 int pending=pages,busy=0,waits=0,timerBudget=0;uint64_t t0=nowMs();
 while(pending>0){
  assert(nowMs()-t0<15000);assert(!sc.WriterFailed());sc.Poll();
  const auto queued=q.BufferedBytes(),held=sc.HeldBytes();
  for(auto &s:slots){if(s.idx>=0)continue;if(LaunchMemoryBlocked(queued,held,pc.maxBufferedBytes,q.ReadyCount()))break;
   int pg=find();if(pg<0)break;s.idx=pg;launched[pg]=1;s.bytes.clear();s.url="http://127.0.0.1:"+std::to_string(port)+"/"+std::to_string(pg);curl_easy_setopt(s.h,CURLOPT_URL,s.url.c_str());assert(curl_multi_add_handle(m,s.h)==CURLM_OK);++busy;
  }
  int running=0;assert(curl_multi_perform(m,&running)==CURLM_OK);int left=0;CURLMsg* msg;
  while((msg=curl_multi_info_read(m,&left))){
   if(msg->msg!=CURLMSG_DONE)continue;assert(msg->data.result==CURLE_OK);
   auto it=std::find_if(slots.begin(),slots.end(),[&](const Slot&s){return s.h==msg->easy_handle;});assert(it!=slots.end());int pg=it->idx;assert(pg>=0);
   long status=0;curl_easy_getinfo(it->h,CURLINFO_RESPONSE_CODE,&status);assert(status==200);assert(curl_multi_remove_handle(m,it->h)==CURLM_OK);it->idx=-1;--busy;
   assert(m3::imageCompleteBytes(reinterpret_cast<const uint8_t*>(it->bytes.data()),it->bytes.size()));
   ReadyPage page;page.index=pg;page.data.swap(it->bytes);char name[24];snprintf(name,sizeof(name),"%04d.png",pg+1);page.entryName=name;page.httpStatus=status;assert(sc.OfferPage(std::move(page)));--pending;if(!sc.UsesWriterThread())sc.Poll();
  }
  if(pending){
   if(busy){int fds=0;assert(curl_multi_wait(m,nullptr,0,30,&fds)==CURLM_OK);if(!fds)SleepMs(5);}
   else{bool block=LaunchMemoryBlocked(q.BufferedBytes(),sc.HeldBytes(),pc.maxBufferedBytes,q.ReadyCount());int delay=newPolicy?IdleLaunchDelayMs(true,block,block?-1:find()):15;if(delay){++waits;timerBudget+=delay;SleepMs(delay);}}
  }
 }
 for(auto&s:slots)curl_easy_cleanup(s.h);curl_multi_cleanup(m);curl_global_cleanup();
 auto r=sc.Finalize(nullptr);assert(r.ok&&r.writtenPages==pages);assert(std::rename((path+".part").c_str(),path.c_str())==0);
 printf("mode=%d conns=%d elapsed_ms=%llu idle_waits=%d idle_budget_ms=%d payload=%llu\n",newPolicy,conns,(unsigned long long)(nowMs()-t0),waits,timerBudget,(unsigned long long)r.stats.payloadBytes);
}
