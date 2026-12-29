// Scoped libcurl connection cache for one synchronous multi-chapter queue.
// Only the queue's UI/network owner accesses it. No easy handles, callbacks,
// request headers or credentials survive a chapter boundary.
#pragma once
#include <curl/curl.h>

namespace download_pipeline {
class QueueMultiPool {
 public:
  QueueMultiPool()=default;
  ~QueueMultiPool(){Reset();}
  QueueMultiPool(const QueueMultiPool&)=delete;
  QueueMultiPool& operator=(const QueueMultiPool&)=delete;

  CURLM* Acquire(int cap) {
    if(cap!=1&&cap!=2){Reset();return nullptr;}
    if(multi_&&cap_==cap)return multi_;
    Reset();
    multi_=curl_multi_init();
    if(!multi_)return nullptr;
    // Exactly the previous per-chapter cache and host limits. The caller
    // still owns 1 Old / 2 New easy slots, so active transfers cannot grow.
    if(curl_multi_setopt(multi_,CURLMOPT_MAXCONNECTS,(long)cap+1L)!=CURLM_OK||
       curl_multi_setopt(multi_,CURLMOPT_MAX_HOST_CONNECTIONS,(long)cap)!=CURLM_OK){
      Reset();return nullptr;
    }
    cap_=cap;
    return multi_;
  }

  // All easy handles must first be detached and destroyed by the chapter.
  void Reset() {
    if(multi_)curl_multi_cleanup(multi_);
    multi_=nullptr;cap_=0;
  }
 private:
  CURLM* multi_=nullptr;
  int cap_=0;
};
}
