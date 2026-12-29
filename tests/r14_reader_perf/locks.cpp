#include "formats/mupdf/mupdf_common.h"
#include <cassert>
#include <atomic>
#include <thread>
#include <cstdio>
int main(){
 std::atomic<bool> go{false};
 int critical=0;
 std::vector<std::thread> threads;
 for(int i=0;i<8;++i)threads.emplace_back([&]{
  while(!go.load())std::this_thread::yield();
  for(int n=0;n<1000;++n){
   InitMuPdfLocks();
   g_mupdf_locks_ctx.lock(g_mupdf_locks_ctx.user,0);
   ++critical;
   g_mupdf_locks_ctx.unlock(g_mupdf_locks_ctx.user,0);
  }
 });
 go=true;
 for(auto &t:threads)t.join();
 assert(critical==8000);
 assert(hostLockInitCount==FZ_LOCK_MAX);
 printf("PASS %d concurrent initialization requests, %d actual FZ lock initializations\n",critical,(int)hostLockInitCount);
}
