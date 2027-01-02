// Main-thread chapter navigation. Only the matching series can supply a neighbor.
string autoTarget15,legacyParent15;
inline int direction16(int page,int count){
 if(page<0||page>=count)return 0;
 return count-1-page<=5?1:page<3?-1:0;
}
struct Adjacent15 {
 Network net;
 CURLM *multi=nullptr;
 CURL *handle=nullptr;
 string active,body,attempt,prepared,imageUrl,requestRef;
 string inmangaHtml;
 List indexPages;
 bool indexReady=false,inmangaIndex=false,inmangaSecond=false;
 map<string,string> images16;
 size_t cursor=0;
 bool reverse=false;
 uint32_t transferId=0;
 u64 started=0;
 bool inFlight=false,recorded=false;
 static size_t receive16(char *ptr,size_t size,size_t n,void *opaque){
  auto &self=*static_cast<Adjacent15*>(opaque);
  size_t remaining=6u*1024u*1024u;
  for(const auto &item:self.images16){if(item.second.size()>remaining)return 0;remaining-=item.second.size();}
  const size_t limit=min(remaining,size_t(3u*1024u*1024u));
  if(!policy::WithinResponseLimit(self.body,size,n,limit))return 0;
  if(!network_buffer_guard::Allow(self.body.capacity(),self.body.size()+size*n,limit,true))return 0;
  self.body.append(ptr,size*n);return size*n;
 }
 string candidate()const{
  if(cursor>=urls.size()||cursor>=(reverse?2u:3u))return "";
  return urls[reverse?urls.size()-1-cursor:cursor];
 }
 void schedule(){
  if(handle||prepared.empty())return;
  string next=candidate();if(next.empty())return;
  ++cursor;imageUrl=next;start(next,true);
 }
 List urls;
 u64 stamp=0;
 int lastPage=-1;
 void cancelRequest(bool completed=false){
  if(handle){
   if(!completed){
    audit19::prediction("request_drop",-1,audit19::urlId(active),"detached",-1,-1,osGetTime()-started,transferId);
    // A dropped prediction consumed network/time. Count it as a voluntary
    // cancellation (ok=false, cancelled=true) without inflating failures.
    if(inFlight&&!recorded){
     long status=0,conns=0,redirs=0;
     double dns=0,tcp=0,tls=0,first=0,total=0;
     curl_easy_getinfo(handle,CURLINFO_RESPONSE_CODE,&status);
     curl_easy_getinfo(handle,CURLINFO_NAMELOOKUP_TIME,&dns);
     curl_easy_getinfo(handle,CURLINFO_CONNECT_TIME,&tcp);
     curl_easy_getinfo(handle,CURLINFO_APPCONNECT_TIME,&tls);
     curl_easy_getinfo(handle,CURLINFO_STARTTRANSFER_TIME,&first);
     curl_easy_getinfo(handle,CURLINFO_TOTAL_TIME,&total);
     curl_easy_getinfo(handle,CURLINFO_NUM_CONNECTS,&conns);
     curl_easy_getinfo(handle,CURLINFO_REDIRECT_COUNT,&redirs);
     manga_net::RecordHttp((uint64_t)body.size(),conns,redirs,
       false /*timedOut*/,false /*retried*/,
       long(dns*1000),long(tcp*1000),long(tls*1000),long(first*1000),long(total*1000),
       false /*ok*/,true /*cancelled: voluntary drop, not CURLE_ABORTED_BY_CALLBACK*/);
    }
   }
   curl_multi_remove_handle(multi,handle);curl_easy_cleanup(handle);handle=nullptr;
  }
  inFlight=false;recorded=false;
  active.clear();string().swap(body);string().swap(inmangaHtml);string().swap(requestRef);
  inmangaIndex=false;inmangaSecond=false;
  if(!completed){indexReady=false;indexPages.clear();}
 }
 void clear(bool keepPool=false){
  cancelRequest();if(!keepPool&&multi){curl_multi_cleanup(multi);multi=nullptr;}
  if(!keepPool&&net.h){curl_easy_cleanup(net.h);net.h=nullptr;}
  imageUrl.clear();images16.clear();cursor=0;attempt.clear();prepared.clear();urls.clear();lastPage=-1;
 }
 ~Adjacent15(){clear();}
 void start(const string &url,bool image=false){
  if(url.empty()||handle||url==attempt||url==prepared)return;
  // InManga chapter page lists need a second HTTP request for controls. Run
  // both non-blockingly on the existing curl_multi engine: the UI thread only
  // polls, and a single handle/multi keeps the current concurrency.
  const bool inmangaChapter=!image&&providerOf(url)=='I'&&inmangaChapterUrl(url);
  if(!image&&providerOf(url)=='I'&&!inmangaChapter)return;
  attempt=url;
  if(!net.init())return;
  if(!multi){multi=curl_multi_init();if(multi)curl_multi_setopt(multi,CURLMOPT_MAXCONNECTS,4L);}
  if(!multi)return;
  handle=curl_easy_duphandle(net.h);if(!handle)return;
  manga_online::AttachShare(handle);
  active=url;started=osGetTime();body.clear();inFlight=false;recorded=false;
  inmangaIndex=inmangaChapter;inmangaSecond=false;string().swap(inmangaHtml);
  transferId=audit19::nextTransfer();
  audit19::prediction("request",-1,audit19::urlId(url),image?"image":"index",-1,-1,0,transferId);
  const string fetchUrl=image?url:providerApiUrl(url);
  requestRef=image?prepared:(providerOf(url)=='M'?string(MSITE)+"/":string());
  curl_easy_setopt(handle,CURLOPT_URL,fetchUrl.c_str());
  curl_easy_setopt(handle,CURLOPT_WRITEDATA,&body);
  curl_easy_setopt(handle,CURLOPT_REFERER,requestRef.empty()?nullptr:requestRef.c_str());
  if(image){
   curl_easy_setopt(handle,CURLOPT_WRITEFUNCTION,receive16);
   curl_easy_setopt(handle,CURLOPT_WRITEDATA,this);
  }
  curl_easy_setopt(handle,CURLOPT_NOPROGRESS,1L);
  curl_easy_setopt(handle,CURLOPT_CONNECTTIMEOUT,8L);
  curl_easy_setopt(handle,CURLOPT_LOW_SPEED_LIMIT,1024L);
  curl_easy_setopt(handle,CURLOPT_LOW_SPEED_TIME,10L);
  curl_easy_setopt(handle,CURLOPT_DNS_CACHE_TIMEOUT,300L);
  curl_easy_setopt(handle,CURLOPT_BUFFERSIZE,65536L);
  curl_easy_setopt(handle,CURLOPT_TIMEOUT,image?30L:12L);
  if(curl_multi_add_handle(multi,handle)!=CURLM_OK)cancelRequest();
  else {inFlight=true;recorded=false;}
 }
 bool poll(string &url,string &html){
  if(!handle)return false;
  int running=0;
  if(curl_multi_perform(multi,&running)!=CURLM_OK){cancelRequest();return false;}
  if(running)return false;
  int pending=0;auto msg=curl_multi_info_read(multi,&pending);
  long code=0;curl_easy_getinfo(handle,CURLINFO_RESPONSE_CODE,&code);
  double dns=0,tcp=0,tls=0,first=0,total=0;long conns=0,redirs=0;
  curl_easy_getinfo(handle,CURLINFO_NAMELOOKUP_TIME,&dns);
  curl_easy_getinfo(handle,CURLINFO_CONNECT_TIME,&tcp);
  curl_easy_getinfo(handle,CURLINFO_APPCONNECT_TIME,&tls);
  curl_easy_getinfo(handle,CURLINFO_STARTTRANSFER_TIME,&first);
  curl_easy_getinfo(handle,CURLINFO_TOTAL_TIME,&total);
  curl_easy_getinfo(handle,CURLINFO_NUM_CONNECTS,&conns);
  curl_easy_getinfo(handle,CURLINFO_REDIRECT_COUNT,&redirs);
  const CURLcode rc=msg?msg->data.result:CURLE_OK;
  bool ok=msg&&rc==CURLE_OK&&code==200;
  // R08F2B: do not count a spurious poll without CURLMSG_DONE as a request.
  if(msg){
   manga_net::RecordHttp((uint64_t)body.size(),conns,redirs,
     rc==CURLE_OPERATION_TIMEDOUT,false,
     long(dns*1000),long(tcp*1000),long(tls*1000),long(first*1000),long(total*1000),ok,
     rc==CURLE_ABORTED_BY_CALLBACK);
   inFlight=false;recorded=true;
  }
  if(inmangaIndex&&!inmangaSecond){
   url=active;
   audit19::prediction("response",-1,audit19::urlId(url),ok?"ok":"failed",(int)code,
     msg?(int)msg->data.result:-1,osGetTime()-started,transferId,
     ("bytes="+to_string(body.size())+" stage=chapter").c_str());
   if(!ok){metric("neighbor_failure",url,started);cancelRequest(true);return true;}
   inmangaHtml.swap(body);
   curl_multi_remove_handle(multi,handle);
   curl_easy_setopt(handle,CURLOPT_URL,inmangaControlsUrl(active).c_str());
   curl_easy_setopt(handle,CURLOPT_REFERER,active.c_str());
   curl_easy_setopt(handle,CURLOPT_WRITEDATA,&body);
   body.clear();
   if(curl_multi_add_handle(multi,handle)!=CURLM_OK){metric("neighbor_failure",url,started);cancelRequest(true);return true;}
   inFlight=true;recorded=false;
   inmangaSecond=true;
   return false;
  }
  url=active;
  audit19::prediction("response",-1,audit19::urlId(url),ok?"ok":"failed",(int)code,
    msg?(int)msg->data.result:-1,osGetTime()-started,transferId,
    ("bytes="+to_string(body.size())+(inmangaIndex?" stage=controls":"")).c_str());
  metric(ok?"neighbor_ready":"neighbor_failure",url,started);
  if(ok){
   if(inmangaIndex){
    indexPages=inmangaPageUrls(body,inmangaHtml,url);indexReady=true;
   }else html.swap(body);
  }
  cancelRequest(true);return true;
 }
};
Adjacent15 adjacent15;

// Main thread only. Keep at most two complete menu predictions. No sockets
// or partial responses are stored here. Entries expire with their original index.
struct MenuPage20 {
 string chapter,image,bytes;
 List urls;
 u64 stamp=0;
 void release(){
  string().swap(chapter);string().swap(image);string().swap(bytes);
  List().swap(urls);stamp=0;
 }
 size_t charge()const{
  size_t n=bytes.capacity()+image.capacity()+chapter.capacity()+urls.capacity()*sizeof(string);
  for(const auto &u:urls)n+=u.capacity();
  return n;
 }
};
struct Prediction17{
 MenuPage20 recent[2];
 static size_t menuCap(){return 3u*1024u*1024u;}
 void forget(){for(auto &slot:recent)slot.release();}
 void park(){
  if(!valid(chapter)||chapter.empty())return;
  auto it=job.images16.find(job.imageUrl);
  if(it==job.images16.end()||it->second.empty())return;
  MenuPage20 next;
  next.chapter=chapter;next.image=job.imageUrl;next.stamp=job.stamp;
  next.urls.swap(job.urls);next.bytes.swap(it->second);
  if(next.charge()>menuCap())return;
  if(recent[0].chapter!=chapter){recent[1].release();recent[1]=move(recent[0]);}
  recent[0].release();
  recent[0]=move(next);
  if(recent[1].chapter==chapter||recent[0].charge()+recent[1].charge()>menuCap())
   recent[1].release();
  audit19::prediction("menu_park",page,audit19::urlId(recent[0].image),"complete");
 }
 bool recover(const string &u,int saved,int count){
  for(auto &slot:recent){
   if(slot.chapter.empty())continue;
   if(osGetTime()-slot.stamp>=90000){slot.release();continue;}
   if(slot.chapter!=u||slot.urls.empty())continue;
   const int wanted=usableBookmark19(saved,count,(int)slot.urls.size())?saved:0;
   if(slot.urls[wanted]!=slot.image)continue;
   job.clear(true);chapter=u;tried=true;page=wanted;total=(int)slot.urls.size();
   job.prepared=u;job.stamp=slot.stamp;job.urls.swap(slot.urls);
   job.imageUrl=slot.image;job.images16[job.imageUrl].swap(slot.bytes);
   slot.release();
   audit19::prediction("menu_hit",page,audit19::urlId(job.imageUrl),"exact");
   return true;
  }
  return false;
 }
 Adjacent15 job;
 string key,chapter;
 int page=0,total=0;
 u64 since=0;
 bool tried=false;
 void reset(bool keepPool=false){job.clear(keepPool);key.clear();chapter.clear();tried=false;page=total=0;}
 void select(const string &u){
  if(key==u)return;
  park();reset(!u.empty());key=u;since=osGetTime();
 }
 void pump(bool warm=true){
  string url,data;
  if(!job.poll(url,data))return;
  if(job.indexReady){
   job.indexReady=false;List list;list.swap(job.indexPages);
   if(chapter.empty()||url!=chapter||list.empty()||list.size()>policy::kMaxPages){
    audit19::prediction("index_parse_failed",page,audit19::urlId(url),
                        list.empty()?"no_pages":"too_many_pages");
    return;
   }
   acceptIndex(url,move(list),warm);
   return;
  }
  if(data.empty()){
   audit19::prediction("empty_response",page,audit19::urlId(url),"empty");
   return;
  }
  accept(url,move(data),warm);
 }
 void acceptIndex(const string &url,List list,bool warm){
  if(chapter.empty()||url.empty()||url!=chapter)return;
  if(list.empty()||list.size()>policy::kMaxPages){
   audit19::prediction("index_parse_failed",page,audit19::urlId(url),
                       list.empty()?"no_pages":"too_many_pages");
   return;
  }
  job.prepared=url;job.stamp=osGetTime();job.urls=move(list);
  const int count=(int)job.urls.size();
  if(!usableBookmark19(page,total,count))page=0;
  total=count;
  job.imageUrl=job.urls[page];
  audit19::prediction("index_ready",page,audit19::urlId(url),"ok",200,0,0,
                      0,("pages="+std::to_string(count)).c_str());
  if(warm&&!manga_online::WarmPage(chapter,job.imageUrl))job.start(job.imageUrl,true);
 }
 void accept(const string &url,string data,bool warm){
  if(chapter.empty()||url.empty())return;
  if(url==chapter){
   if(providerOf(chapter)=='I'){
    audit19::prediction("index_skip",page,audit19::urlId(url),"second_request");
    return;
   }
   auto list=fetchPages(job.net,chapter,data);
   acceptIndex(url,move(list),warm);
  }else if(url==job.imageUrl&&valid(chapter)){
   job.images16[url].swap(data);
   audit19::prediction("image_ready",page,audit19::urlId(url),"ok",200,0,0,
                       0,("bytes="+std::to_string(job.images16[url].size())).c_str());
  }
 }
 // A disk index is already an owned list; transfer it to prediction
 // rather than duplicating every URL. A session cache is borrowed, so
 // clone it only when optional prediction has enough spare memory.
 bool seedOwned(const string &u,List &&list,u64 stamp){
  if(list.empty()||list.size()>policy::kMaxPages)return false;
  job.prepared=u;job.urls=move(list);job.stamp=stamp;
  const int count=(int)job.urls.size();
  if(!usableBookmark19(page,total,count))page=0;
  total=count;
  job.imageUrl=job.urls[page];
  if(!manga_online::WarmPage(u,job.imageUrl))job.start(job.imageUrl,true);
  audit19::prediction("index_seed",page,audit19::urlId(u),"ok",200,0,0,0,
                      ("pages="+std::to_string(count)).c_str());
  return true;
 }
 bool seed(const string &u,const List &list,u64 stamp){
  if(!pageListCopyAllowed15(list))return false;
  List copy=list;return seedOwned(u,move(copy),stamp);
 }
 bool valid(const string &u)const{
  return u==job.prepared&&!job.urls.empty()&&osGetTime()-job.stamp<90000;
 }
};
Prediction17 prediction17;


void warmGrid19(Prediction17 &,const string &,const string &);
bool gridBusy19(){return prediction17.job.handle!=nullptr;}
void gridPredict18(const string &parent,const string &chapter,bool localCopy){
 auto &p=prediction17;
 p.select(localCopy?"":chapter);
 if(localCopy)return;
 // R08F2B: start the first-page prediction earlier in the chapter grid.
 // A selection change still cancels and recreates the request, so fast
 // scrolling does not keep stale downloads alive.
 if(!p.tried&&osGetTime()-p.since>=80){
  p.tried=true;p.chapter=chapter;
  warmGrid19(p,parent,chapter);
 }
 if(p.job.handle)p.pump();
}
void gridCancel18(){prediction17.park();prediction17.reset(true);}
