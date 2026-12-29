#include <3ds.h>
#include <atomic>
#include <chrono>
#include <thread>
#include <fstream>
#include <cassert>
#include <cstdio>
// The production module's only service sleep in this fixture is its retry
// backoff. Instrument actual entry without changing sleep duration.
static std::atomic<bool> retrySleeping{false};
static void countedSleep(long long ns){retrySleeping.store(true);svcSleepThread(ns);}
#define svcSleepThread countedSleep
#include "../../source/shared/manga_online.cpp"
#undef svcSleepThread
int main(int argc,char**argv){using namespace manga_online;assert(argc==3);std::string base=argv[1],mode=argv[2],ch=base+"/chapter",url=base+"/"+mode;
 CbzPageEntry p;p.path=url;p.normalized_path=ch;Prepare("fixture.cbz",ch,{url});
 std::vector<unsigned char> data;std::atomic<bool> cancel{false};
 bool ok=false;std::atomic<bool> finished{false};const auto start=std::chrono::steady_clock::now();
 std::thread worker([&]{ok=Read(p,&data,8*1024*1024,&cancel);finished=true;});
 const auto timeout=start+std::chrono::seconds(3);
 while(!retrySleeping.load()&&!finished.load()&&std::chrono::steady_clock::now()<timeout)std::this_thread::sleep_for(std::chrono::milliseconds(1));
 assert(retrySleeping&&!finished);
 if(mode=="cancel"){std::this_thread::sleep_for(std::chrono::milliseconds(20));cancel=true;}
 const auto now=std::chrono::steady_clock::now();worker.join();
 const auto wait=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-now).count();
 const auto total=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count();
 if(mode=="cancel"){assert(!ok&&data.empty()&&inflight19.empty()&&!CachedPage(p));}else{const std::vector<unsigned char> expected={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,8,0,0,0,8,8,2,0,0,0,75,109,41,220,0,0,0,17,73,68,65,84,120,156,99,40,78,57,129,21,49,12,45,9,0,116,224,103,193,150,117,7,242,0,0,0,0,73,69,78,68,174,66,96,130};assert(ok&&data==expected&&CachedPage(p)&&inflight19.empty());}
 const auto metrics=manga_net::Read();printf("mode=%s success=%d wait_after_cancel_ms=%lld elapsed_ms=%lld retries=%llu cancels=%llu bytes=%zu\n",mode.c_str(),ok,(long long)wait,(long long)total,(unsigned long long)metrics.retries,(unsigned long long)metrics.cancels,data.size());
}
