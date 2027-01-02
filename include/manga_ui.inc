// Adapted from Ani3DS src/gui.c e037ae1 (GPLv3), 2026-12-19.
// Software BGR framebuffer, manga-specific actions and black theme.

map<string,Pixels> art;
static hero_cover::State heroCover;
map<string,string> images,coverFallback,synopsis,owners;
List visible,feed,feedK,feedR,feedM;
string query;
int tab=0;
string idof(const string&u){
 unsigned h=2166136261u;for(unsigned char c:u)h=(h^c)*16777619u;
 return to_string(h);
}
string thumb(const string&u){return paths::GetCacheBaseDir()+"/m"+idof(u)+".rgb";}
string reliableAlternateFor(const string&u);
void remember(string file,string u,string chapter="",bool deferLibrarySave=false){
 const string key="ref"+idof(file);
 const List record=chapter.empty()?List{u}:List{u,chapter};
 // Existing downloaded chapters already have this ref; skip sync/backup/
 // rename only for a complete and byte-identical primary, never a fallback.
 // Keep the existing Return-job ordering even if there is no ref write.
 persistDrainReturnMain();
 if(!fileMatchesText(path(key),serializeList15(record))&&!save(key,record)){
  // An unreadable SD or a possible filename hash collision must not create
  // a contradictory owner in RAM/the unified library. The CBZ itself is
  // still available in the SD tab; a subsequent open can retry the ref.
  const auto prior=load(key);
  if(!prior.empty())owners[file]=prior.front();else owners.erase(file);
  audit19::httpf("ref_write persisted=0\n");return;
 }
 owners[file]=u;
 libraryDownload(file,u,chapter,deferLibrarySave);
}
string owner(string s){
 if(starts(s,"https://"))return s;
 if(!owners.count(s)){auto v=load("ref"+idof(s));owners[s]=v.empty()?s:v.front();}
 return owners[s];
}
string titleOf(string s){
 char prov=providerOf(s);
 string raw=prov=='I'?seriesIdSlug(s):prov=='R'?last(withoutSlash(s)):last(s);
 string t=pretty(raw);
 if(prov=='K'&&t.find('.')!=string::npos)t=t.substr(0,t.rfind('.'));
 if(t.size()>4&&t.substr(t.size()-4)==".cbz")t.resize(t.size()-4);
 for(size_t i=0;i<t.size();i++)if(!i||t[i-1]==' ')t[i]=toupper((unsigned char)t[i]);
 return t;
}
bool equalsCI(const string&a,const string&b){
 if(a.size()!=b.size())return false;
 for(size_t i=0;i<a.size();i++)if(!asciiIeq(a[i],b[i]))return false;
 return true;
}
size_t findTagCI(const string&html,const string&name,size_t from){
 for(size_t i=from;i<html.size();i++){
  if(html[i]!='<'||!startsI(html,i+1,name))continue;
  const size_t after=i+1+name.size();
  if(after>=html.size()||htmlSpace(html[after])||html[after]=='>'||html[after]=='/')return i;
 }
 return string::npos;
}
string meta(const string&html,string key){
 size_t i=findTagCI(html,"meta",0);
 while(i!=string::npos){
  auto e=tagEnd(html,i);if(e==string::npos)break;
  string tag=html.substr(i,e-i);i=findTagCI(html,"meta",e+1);
  if(!equalsCI(attr(tag,"property"),key)&&!equalsCI(attr(tag,"name"),key))continue;
  string s=attr(tag,"content");
  const bool urlKey=key=="og:image"||key=="og:image:secure_url"||key=="twitter:image"||key=="twitter:image:src";
  if(urlKey)return s.size()<=2048?s:"";
  return s.size()>320?s.substr(0,320):s;
 }
 return "";
}
string trimCopy(string s){
 size_t a=0,b=s.size();
 while(a<b&&htmlSpace(s[a]))a++;
 while(b>a&&htmlSpace(s[b-1]))b--;
 return s.substr(a,b-a);
}
string coverUrl(string url,const string&b){
 url=trimCopy(url);
 if(url.empty()||url.size()>2048)return "";
 if(url.find_first_of("\r\n\t ")==string::npos?false:true)return "";
 const string lower=[&](){string v=url.substr(0,min<size_t>(url.size(),16));for(char&c:v)c=tolower((unsigned char)c);return v;}();
 if(starts(lower,"data:")||starts(lower,"javascript:")||starts(lower,"mailto:")||url[0]=='#')return "";
 if(starts(url,"//"))url="https:"+url;
 else if(url[0]=='/')url=b+url;
 else if(starts(url,"http://"))url="https://"+url.substr(7);
 else if(!starts(url,"https://")){
  while(starts(url,"./"))url=url.substr(2);
  if(url.empty()||url[0]=='/'||url[0]=='?')return "";
  url=b+"/"+url;
 }
 if(!starts(url,"https://")||url.size()>2048)return "";
 if(url.find_first_of("\r\n\t ")==string::npos?false:true)return "";
 return url;
}
string extractCoverUrl(const string&html,const string&b){
 const char prov=providerOf(b);
 if(prov=='L'){
  size_t at=html.find("lc-cover-lg");
  if(at!=string::npos){
   size_t img=html.find("<img",at);
   if(img!=string::npos&&img<at+1200){
    auto e=tagEnd(html,img);
    if(e!=string::npos){string u=coverUrl(attr(html.substr(img,e-img),"src"),b);if(!u.empty())return u;}
   }
  }
 }
 if(prov=='I'){
  size_t at=0;
  while((at=html.find("https://cdn1.intomanga.com/i/m/",at))!=string::npos){
   size_t e=at;while(e<html.size()&&html[e]!='"'&&html[e]!='\''&&html[e]!='<'&&html[e]!=' '&&html[e]!='\\')e++;
   string u=coverUrl(html.substr(at,e-at),b);if(!u.empty())return u;
   at=e+1;
  }
 }
 for(auto key:{"og:image","og:image:secure_url","twitter:image","twitter:image:src"}){
  string u=coverUrl(meta(html,key),b);
  if(!u.empty())return u;
 }
 size_t i=findTagCI(html,"link",0);
 while(i!=string::npos){
  auto e=tagEnd(html,i);if(e==string::npos)break;
  string tag=html.substr(i,e-i);i=findTagCI(html,"link",e+1);
  string rel=attr(tag,"rel");
  for(char&c:rel)c=tolower((unsigned char)c);
  if(rel.find("image_src")==string::npos)continue;
  string u=coverUrl(attr(tag,"href"),b);
  if(!u.empty())return u;
 }
 return "";
}
string srcsetUrl(const string&v){
 const size_t end=v.find(',');
 size_t space=v.find_first_of(" \t\r\n");
 size_t cut=min(end,space);
 return v.substr(0,cut);
}
string firstImageUrl(const string&block,const string&b){
 size_t i=0;
 while(i<block.size()){
  size_t tagPos=block.find('<',i);if(tagPos==string::npos)break;
  size_t namePos=tagPos+1;
  bool img=startsI(block,namePos,"img");
  if(!img){i=tagPos+1;continue;}
  size_t end=tagEnd(block,tagPos);if(end==string::npos)break;
  string tag=block.substr(tagPos,end-tagPos);i=end+1;
  string u;
  for(auto key:{"data-src","data-lazy-src","data-lazy","lazy-src","data-original","data-echo","data-url","data-bg","src"}){
   u=coverUrl(attr(tag,key),b);if(!u.empty())break;
  }
  if(u.empty()){
   string set=attr(tag,"data-srcset");if(set.empty())set=attr(tag,"srcset");
   if(!set.empty())u=coverUrl(srcsetUrl(set),b);
  }
  // MangaKatana lazy covers are WebP with a JPEG twin: use JPEG when present.
  if(starts(u,K+"/imgs/cover/")&&u.size()>5&&u.compare(u.size()-5,5,".webp")==0){
   string jpg=u.substr(0,u.size()-5)+".jpg";
   u=jpg;
  }
  if(!u.empty())return u;
 }
 return "";
}
void discover(const string&html,const string&b){
 // Inspect actual anchor attributes, including spaced "=" and repeated
 // title/image links. Never borrow the preceding card's artwork.
 size_t pos=0;
 while((pos=findTagCI(html,"a",pos))!=string::npos){
  size_t end=tagEnd(html,pos);
  if(end==string::npos)break;
  string u=attr(html.substr(pos,end-pos),"href");
  pos=end+1;
  if(starts(u,"/"))u=b+u;
  if(!u.empty() && u.back()=='/')u.pop_back();
  // LeerCapitulo result URLs keep a trailing slash in links(); use the same
  // canonical key here so discover(), images and cover() always agree.
  if(b==L && series(u,b))u=withoutSlash(u)+"/";
  else if(!series(u,b))continue;
  if(!series(u,b))continue;
  size_t limit=min(html.size(),pos+4096);
  string block=html.substr(pos,limit-pos);
  size_t close=block.find("</a");
  size_t next=findTagCI(block,"a",0);
  string url=firstImageUrl(block.substr(0,min(close,next)),b);
  if(!url.empty())images[u]=url;
 }
}
bool writeThumbAtomic(const string&file,const Pixels&pix){
 string tmp=file+".tmp",bak=file+".bak";
 remove(tmp.c_str());
 FILE*f=fopen(tmp.c_str(),"wb");
 if(!f)return false;
 bool ok=fwrite(pix.data(),1,pix.size(),f)==pix.size()&&fflush(f)==0;
 if(fclose(f)!=0)ok=false;
 if(!ok){remove(tmp.c_str());return false;}
 remove(bak.c_str());
 bool had=rename(file.c_str(),bak.c_str())==0;
 if(rename(tmp.c_str(),file.c_str())!=0){
  if(had)rename(bak.c_str(),file.c_str());
  remove(tmp.c_str());return false;
 }
 if(had)remove(bak.c_str());
 return true;
}
map<string,u64> ages,missing;
u64 sequence=0;
string trace;
void metric(const char *event,const string&key,u64 start){
 audit19::coverf("cover_metric open_id=%llu event=%s id=%s ms=%llu\n",
   (unsigned long long)audit19::currentId(),event?event:"none",idof(key).c_str(),
   (unsigned long long)(osGetTime()-start));
}
void flushMetrics(){audit19::flushCovers();}
void trimArt(size_t limit){
 while(art.size()>limit){
  auto victim=art.end();
  for(auto i=art.begin();i!=art.end();++i)
   if(find(visible.begin(),visible.end(),i->first)==visible.end() &&
      (victim==art.end()||ages[i->first]<ages[victim->first]))victim=i;
  if(victim==art.end())victim=art.begin();
  ages.erase(victim->first);art.erase(victim);
 }
}
void makeRoomForArt(const string&u){
 if(!art.count(u))trimArt(policy::kMaxReaderArt-1);
 ages[u]=++sequence;missing.erase(u);
}
map<string,Pixels> pendingWrites;
void flushOne(){
 if(pendingWrites.empty())return;
 auto it=pendingWrites.begin();u64 t=osGetTime();
 bool ok=writeThumbAtomic(thumb(it->first),it->second);
 metric(ok?"write":"write_failed",it->first,t);
 pendingWrites.erase(it);
}
bool installCover(const string &u,Pixels &pix){
 if(pix.size()!=policy::kThumbBytes)return false;
 // A new real source thumbnail supersedes any previous high version.
 heroCover.invalidate(u);
 if(pendingWrites.size()>=12)pendingWrites.erase(pendingWrites.begin());
 pendingWrites[u]=pix;
 makeRoomForArt(u);art[u]=move(pix);return true;
}
bool decodeCoverBytes(const string&u,const unsigned char* bytes,size_t size,bool existingLocal=false){
 Pixels pix,high;
 // Local first-page recovery already reads and decodes the original image
 // on this path. Reuse that RGB raster; no additional SD read, network or
 // full decode. WebP would need another decode, so skip optional quality
 // on this synchronous legacy path.
 bool enhance=existingLocal&&heroCover.selected(u)&&
  !(bytes&&size>=12&&memcmp(bytes,"RIFF",4)==0&&memcmp(bytes+8,"WEBP",4)==0);
 if(!makeThumbnailBytes(bytes,size,pix,enhance?&high:nullptr)||!installCover(u,pix))return false;
 if(enhance)heroCover.publish(u,high);
 return true;
}
bool decodeCover(const string&u,const string&bytes){
 return decodeCoverBytes(u,reinterpret_cast<const unsigned char*>(bytes.data()),bytes.size());
}
void cacheRead(const string&u){
 if(art.count(u)){ages[u]=++sequence;return;}
 u64 t=osGetTime();
 if(missing.count(u)&&missing[u]>t)return;
 FILE*f=fopen(thumb(u).c_str(),"rb");
 if(!f){if(missing.size()>128)missing.clear();missing[u]=t+10000;return;}
 Pixels v(policy::kThumbBytes);
 bool ok=fread(v.data(),1,v.size(),f)==v.size()&&fgetc(f)==EOF;
 fclose(f);
 if(!ok){remove(thumb(u).c_str());return;}
 makeRoomForArt(u);art[u]=move(v);metric("disk",u,t);
}
const Pixels& artFor(const string&u){
 static const Pixels none;
 auto i=art.find(u);return i==art.end()?none:i->second;
}
// The map and metrics stay on the menu thread. Only the detached pixel
// buffer below is accessed by the writer until its release publication.
struct ThumbWriter13 {
#ifdef __3DS__
 Thread thread=nullptr;
 LightEvent wake;
 atomic<int> phase{0};
 string file,key;
 Pixels pixels;
 bool ok=false;
 u64 start=0;
 static void run(void *ptr){
  auto &w=*static_cast<ThumbWriter13*>(ptr);
  for(;;){
   LightEvent_Wait(&w.wake);LightEvent_Clear(&w.wake);
   int action=w.phase.load(memory_order_acquire);
   if(action==3)return;
   if(action!=1)continue;
   w.ok=writeThumbAtomic(w.file,w.pixels);
   w.phase.store(2,memory_order_release);
  }
 }
 bool collect(bool wait){
  while(phase.load(memory_order_acquire)==1){
   if(!wait)return false;
   svcSleepThread(1000000);
  }
  if(phase.load()==2){
   metric(ok?"write":"write_failed",key,start);
   phase.store(0);
  }
  return true;
 }
 ~ThumbWriter13(){
  if(!thread)return;
  collect(true);phase.store(3);LightEvent_Signal(&wake);
  while(threadJoin(thread,UINT64_MAX)!=0)svcSleepThread(1000000);
  threadFree(thread);
 }
#endif
 void pump(bool drain=false){
#ifdef __3DS__
  if(!collect(drain))return;
  if(!drain&&!pendingWrites.empty()){
   if(!thread){
    LightEvent_Init(&wake,RESET_STICKY);
    thread=threadCreate(run,this,65536,0x33,-2,false);
   }
   if(thread){
    auto it=pendingWrites.begin();key=it->first;file=thumb(key);
    pixels=move(it->second);pendingWrites.erase(it);
    start=osGetTime();phase.store(1,memory_order_release);LightEvent_Signal(&wake);return;
   }
  }
#endif
  do{flushOne();}while(drain&&!pendingWrites.empty());
 }
};
struct Decoder12{
 Pixels decoded,high;
 bool wantHigh=false,qualityOnly=false;
 string bytes;
#ifdef __3DS__
 Thread job=nullptr;
 LightEvent wake;
 atomic<int> state{0}; // idle, queued, published, shutdown
 static void run(void *self){
  Decoder12 &d=*static_cast<Decoder12*>(self);
  for(;;){
   LightEvent_Wait(&d.wake);LightEvent_Clear(&d.wake);
   int action=d.state.load(memory_order_acquire);
   if(action==3)return;
   if(action!=1)continue;
   makeThumbnail(d.bytes,d.decoded,d.wantHigh?&d.high:nullptr,d.qualityOnly);
   d.state.store(2,memory_order_release);
  }
 }
 bool start(string&src,bool hero=false,bool onlyHigh=false){
  if(!job){
   LightEvent_Init(&wake,RESET_STICKY);
   job=threadCreate(run,this,384u*1024u,0x31,-2,false);
  }
  if(!job)return false;
  bytes.swap(src);decoded.clear();high.clear();wantHigh=hero;qualityOnly=onlyHigh;
  state.store(1,memory_order_release);LightEvent_Signal(&wake);return true;
 }
 bool done(bool wait){
  while(state.load(memory_order_acquire)!=2){
   if(!wait)return false;
   svcSleepThread(1000000);
  }
  state.store(0,memory_order_release);return true;
 }
 ~Decoder12(){
  if(!job)return;
  state.store(3,memory_order_release);LightEvent_Signal(&wake);
  while(threadJoin(job,UINT64_MAX)!=0)svcSleepThread(1000000);
  threadFree(job);
 }
#endif
};
size_t receiveCover(char*ptr,size_t size,size_t n,void*data){
 string &s=*static_cast<string*>(data);
 if(!policy::WithinResponseLimit(s,size,n,policy::kMaxCoverBytes))return 0;
 if(!network_buffer_guard::Allow(s.capacity(),s.size()+size*n,policy::kMaxCoverBytes,true))return 0;
 s.append(ptr,size*n);return size*n;
}
struct CoverRetry12 {
 set<string> refreshed,dnsRetried;
 map<string,u64> retryAfter;
};
struct Loader{
 CoverRetry12 &retry;
 explicit Loader(CoverRetry12& shared):retry(shared){}
 CURLM*m=nullptr;bool ownsMulti=false;CURL*h=nullptr;string data,key;bool metadata=false;set<string> attempted;
 bool completed=false;CURLcode completedRc=CURLE_OK;
 Decoder12 *worker=nullptr;
 bool decoding=false,queued=false,heroOnly=false;
 u64 started=0;
 void setSharedMulti(CURLM*shared){m=shared;ownsMulti=false;}
 bool finish(bool wait){
#ifdef __3DS__
  if(decoding && worker->done(wait)){
   decoding=false;worker->bytes.swap(data);
   metric("decode",key,started);
   if(heroOnly){
    attempted.erase(key);
    return heroCover.publish(key,worker->high);
   }
   if(installCover(key,worker->decoded)){
    heroCover.publish(key,worker->high);attempted.erase(key);return true;
   }
   return decodeFailed();
  }
#endif
  return false;
 }
 void clear(bool keepPayload=false){
  finish(true);
  completed=false;completedRc=CURLE_OK;
  if(queued){queued=false;attempted.erase(key);}
  if(h){attempted.erase(key);if(m)curl_multi_remove_handle(m,h);curl_easy_cleanup(h);h=nullptr;}
  // No transport or decoder still owns data after finish/cleanup above.
  // Explicit cancellation is a memory boundary, unlike normal cover polling.
  if(!keepPayload)string().swap(data);
 }
 ~Loader(){clear();if(ownsMulti&&m)curl_multi_cleanup(m);}
 bool tick(Network&net,bool home,bool homeK,const string&other,const string&third,bool busy,bool remangaHome=false,bool mangalibHome=false){
  if(decoding)return finish(false);
  // A quality-only transfer/queued job is disposable on focus change.
  // Never wait for CURL completion just to polish a card user left.
  if(heroOnly&&(h||queued)&&!heroCover.selected(key)){clear();return false;}
  if(queued)return dispatch(busy);
  if(!h){
   key="";metadata=false;heroOnly=false;
   for(auto&u:visible)if(u!=other&&u!=third&&artFor(u).empty()&&images.count(u)&&!attempted.count(u)&&retry.retryAfter[u]<=osGetTime()){key=u;break;}
   if(key.empty() && tab!=3)for(const auto &u:visible){
    if(u!=other&&u!=third&&artFor(u).empty() && series(u,base(u)) && !images.count(u) &&
       !attempted.count(u) && retry.retryAfter[u]<=osGetTime()){
     key=u;metadata=true;break;
    }
   }
   if(key.empty()&&home&&!attempted.count("@")&&retry.retryAfter["@"]<=osGetTime())key="@";
   if(key.empty()&&homeK&&!attempted.count("@K")&&retry.retryAfter["@K"]<=osGetTime())key="@K";
   if(key.empty()&&remangaHome&&!attempted.count("@R")&&retry.retryAfter["@R"]<=osGetTime())key="@R";
   if(key.empty()&&mangalibHome&&!attempted.count("@M")&&retry.retryAfter["@M"]<=osGetTime())key="@M";
   // Only after all ordinary visible-cover and feed work has a lane.
   // Requires existing image URL and stable selection; no metadata fetch
   // just to sharpen an old disk thumbnail, bounded rate/cooldown globally.
   if(key.empty()&&tab!=4&&other.empty()&&third.empty()&&!busy&&
      all_of(visible.begin(),visible.end(),[](const string& u){return !artFor(u).empty();})){
    const string& focus=heroCover.focus;const uint32_t now=(uint32_t)osGetTime();
    if(focus!=other&&focus!=third&&find(visible.begin(),visible.end(),focus)!=visible.end()&&
       !artFor(focus).empty()&&images.count(focus)&&!images[focus].empty()&&
       heroCover.eligible(focus,now)){
     key=focus;heroOnly=true;heroCover.attempt(key,now);
    }
   }
   if(key.empty()||key==other||key==third)return false;
   started=osGetTime();
   attempted.insert(key);if(!net.init()){attempted.erase(key);retry.retryAfter[key]=osGetTime()+30000;return false;}
   if(!m){m=curl_multi_init();ownsMulti=true;if(m)curl_multi_setopt(m,CURLMOPT_MAXCONNECTS,6L);}
   if(!m){attempted.erase(key);return false;}
   h=curl_easy_duphandle(net.h);if(!h){attempted.erase(key);return false;}data.clear();completed=false;completedRc=CURLE_OK;
   manga_online::AttachShare(h);
   const string feedUrl=string(RAPI)+"/api/v2/search/catalog/?ordering=-chapter_date&page=1&count=24";
   const string feedMUrl=string(MAPI)+"/api/manga?sort_by=last_chapter_at&sort_type=desc&page=1";
   const string fetchUrl=key=="@"?P:key=="@K"?K:key=="@R"?feedUrl:key=="@M"?feedMUrl:metadata&&providerOf(key)=='R'?remangaApiUrl(key):metadata&&providerOf(key)=='M'?mangaLibApiUrl(key):metadata?key:images[key];
   curl_easy_setopt(h,CURLOPT_URL,fetchUrl.c_str());
   curl_easy_setopt(h,CURLOPT_REFERER,key=="@"?P.c_str():key=="@K"?K.c_str():key=="@R"||providerOf(key)=='R'?RSITE.c_str():key=="@M"||providerOf(key)=='M'?MSITE.c_str():key.c_str());
   curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,receiveCover);
   curl_easy_setopt(h,CURLOPT_WRITEDATA,&data);
   curl_easy_setopt(h,CURLOPT_NOPROGRESS,1L);
   curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT,6L);
   curl_easy_setopt(h,CURLOPT_LOW_SPEED_LIMIT,1024L);
   curl_easy_setopt(h,CURLOPT_LOW_SPEED_TIME,6L);
   curl_easy_setopt(h,CURLOPT_DNS_CACHE_TIMEOUT,300L);
   curl_easy_setopt(h,CURLOPT_TIMEOUT,12L);
   curl_easy_setopt(h,CURLOPT_NOSIGNAL,1L);
   curl_easy_setopt(h,CURLOPT_MAXFILESIZE,2097152L);
   if(curl_multi_add_handle(m,h)!=CURLM_OK){clear();return false;}
   return false;
  }
  CURLcode rc=CURLE_OK;
  if(ownsMulti){
   int running=0;curl_multi_perform(m,&running);if(running)return false;
   int pending;auto msg=curl_multi_info_read(m,&pending);
   if(!msg)return false;
   rc=msg->data.result;
  }else{
   if(!completed)return false;
   rc=completedRc;completed=false;
  }
  long status=0;curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&status);
  double dns=0,tcp=0,tls=0,first=0,total=0;long conns=0,redirs=0;
  curl_easy_getinfo(h,CURLINFO_NAMELOOKUP_TIME,&dns);
  curl_easy_getinfo(h,CURLINFO_CONNECT_TIME,&tcp);
  curl_easy_getinfo(h,CURLINFO_APPCONNECT_TIME,&tls);
  curl_easy_getinfo(h,CURLINFO_STARTTRANSFER_TIME,&first);
  curl_easy_getinfo(h,CURLINFO_TOTAL_TIME,&total);
  curl_easy_getinfo(h,CURLINFO_NUM_CONNECTS,&conns);
  curl_easy_getinfo(h,CURLINFO_REDIRECT_COUNT,&redirs);
  bool ok=rc==CURLE_OK&&status==200;
  manga_net::RecordHttp((uint64_t)data.size(),conns,redirs,
    rc==CURLE_OPERATION_TIMEDOUT,false,
    long(dns*1000),long(tcp*1000),long(tls*1000),long(first*1000),long(total*1000),ok,
    rc==CURLE_ABORTED_BY_CALLBACK);
  if(!ok){audit19::coverf("cover_http open_id=%llu kind=%s id=%s curl=%d status=%ld bytes=%lu new=%ld dns_ms=%ld connect_ms=%ld tls_ms=%ld total_ms=%ld\n",(unsigned long long)audit19::currentId(),metadata?"detail":key[0]=='@'?"feed":"image",idof(key).c_str(),(int)rc,status,(unsigned long)data.size(),conns,long(dns*1000),long(tcp*1000),long(tls*1000),long(total*1000));}
  metric(ok?"http":"http_error",key,started);
  const bool dnsFailure=rc==CURLE_COULDNT_RESOLVE_HOST;
  // Transfer completed; retain bytes until parsing/decoding finishes.
  clear(ok);
  if(heroOnly&&!ok)return false; // quality-only failures never change URLs or baseline retry policy
  if(dnsFailure && retry.dnsRetried.insert(key).second){
   retry.retryAfter[key]=osGetTime()+1500;
   return false;
  }
  if(ok)retry.dnsRetried.erase(key);
  if(!ok){
   if(!metadata && key[0]!='@'){
    auto fb=coverFallback.find(key);
    if(fb!=coverFallback.end()&&!fb->second.empty()&&fb->second!=images[key]){
     images[key]=fb->second;coverFallback.erase(fb);retry.retryAfter[key]=osGetTime()+800;
     audit19::coverf("cover_fallback open_id=%llu id=%s\n",(unsigned long long)audit19::currentId(),idof(key).c_str());
     return false;
    }
   }
   if(!metadata && key[0]!='@' && retry.refreshed.insert(key).second){
    images.erase(key);retry.retryAfter[key]=osGetTime()+1000;
   }else retry.retryAfter[key]=osGetTime()+30000;
   return false;
  }
    if(metadata){
   retry.refreshed.insert(key);
   if(providerOf(key)=='R'){
    RemangaTitleInfo info;
    if(remangaParseTitle(data,info)&&!info.cover.empty())images[key]=info.cover;
    else retry.retryAfter[key]=osGetTime()+60000;
    return false;
   }
   if(providerOf(key)=='M'){
    MangaLibTitleInfo info;
    if(mangaLibParseTitle(data,info)&&!info.cover.empty())images[key]=info.cover;
    else retry.retryAfter[key]=osGetTime()+60000;
    return false;
   }
   string image=extractCoverUrl(data,base(key));
   if(image.empty()){
    discover(data,base(key));
    if(!images.count(key))retry.retryAfter[key]=osGetTime()+60000;
   }else images[key]=image;
   return false;
 }
  attempted.insert(key);
  if(key=="@"){discover(data,P);auto incoming=links(data,P);if(incoming.empty())return false;feed=move(incoming);if(feed.size()>24)feed.resize(24);if(!feed.empty())save("feedP",feed);return true;}
  if(key=="@K"){discover(data,K);auto incoming=links(data,K);if(incoming.empty())return false;feedK=move(incoming);if(feedK.size()>24)feedK.resize(24);if(!feedK.empty())save("feedK",feedK);return true;}
  if(key=="@R"){
   vector<RemangaCard> cards;if(!remangaParseCards(data,cards)||cards.empty())return false;
   List incoming;
   for(const auto &card:cards){incoming.push_back(card.url);if(!card.cover.empty())images[card.url]=card.cover;}
   feedR=move(incoming);if(feedR.size()>24)feedR.resize(24);
   if(feedR.empty())return false;save("feedR",feedR);return true;
  }
  if(key=="@M"){
   vector<MangaLibCard> cards;if(!mangaLibParseCards(data,cards)||cards.empty())return false;
   List incoming;
   for(const auto &card:cards){incoming.push_back(card.url);if(!card.cover.empty())images[card.url]=card.cover;}
   feedM=move(incoming);if(feedM.size()>24)feedM.resize(24);
   if(feedM.empty())return false;save("feedM",feedM);return true;
  }
  queued=true;
  return dispatch(busy);
 }
 bool dispatch(bool busy){
  if(busy)return false;
  queued=false;started=osGetTime();
#ifdef __3DS__
  if(heroOnly&&!heroCover.selected(key)){attempted.erase(key);return false;}
  const bool enhance=heroOnly||heroCover.selected(key);
  if(enhance)heroCover.attempt(key,(uint32_t)osGetTime());
  if(worker->start(data,enhance,heroOnly)){decoding=true;return false;}
  // Never run an optional high-resolution upgrade on the UI thread.
  if(heroOnly){attempted.erase(key);return false;}
  // Avoid running AV1 on the smaller UI stack.
  if(data.size()>=8 && data.compare(4,4,"ftyp")==0)return decodeFailed();
#endif
  if(heroOnly){attempted.erase(key);return false;}
  if(decodeCover(key,data)){attempted.erase(key);return true;}
  return decodeFailed();
 }
 bool decodeFailed(){
  attempted.erase(key);
  auto fb=coverFallback.find(key);
  if(key.size()>1&&key[0]!='@'&&fb!=coverFallback.end()&&!fb->second.empty()&&fb->second!=images[key]){
   images[key]=fb->second;coverFallback.erase(fb);retry.retryAfter[key]=osGetTime()+800;
   audit19::coverf("cover_fallback open_id=%llu id=%s reason=decode\n",(unsigned long long)audit19::currentId(),idof(key).c_str());
   return false;
  }
  char sig[25]={};
  for(size_t i=0;i<min(size_t(12),data.size());++i)snprintf(sig+2*i,3,"%02x",(unsigned char)data[i]);
  audit19::coverf("cover_decode open_id=%llu id=%s bytes=%lu signature=%s\n",
    (unsigned long long)audit19::currentId(),idof(key).c_str(),(unsigned long)data.size(),sig);
  if(data.empty())audit19::memory("cover_decode_failure",-1,"empty",0,-1);
  if(retry.refreshed.insert(key).second){images.erase(key);retry.retryAfter[key]=osGetTime()+1000;}
  else retry.retryAfter[key]=osGetTime()+60000;
  return false;
 }
};
struct Covers12{
 Decoder12 worker;
 CoverRetry12 retries;
 ThumbWriter13 writer;
 CURLM *sharedMulti=nullptr;
 Loader a,b,c;
 bool freshP=false,freshK=false,freshR=false,freshM=false;
 List previous;u64 since=0;int lastReady=-1;
 void painted(){
  if(visible!=previous){previous=visible;since=osGetTime();lastReady=-1;return;}
  if(visible.empty())return;
  set<string> keys(visible.begin(),visible.end());int ready=0;
  for(auto &k:keys)if(!artFor(k).empty())++ready;
  if(ready!=lastReady){
   metric(("visible_"+to_string(ready)+"_of_"+to_string(keys.size())).c_str(),visible.front(),since);
   lastReady=ready;
  }
 }
 void ensureMulti(){
  if(!sharedMulti){
   sharedMulti=curl_multi_init();
   if(sharedMulti){
    curl_multi_setopt(sharedMulti,CURLMOPT_MAXCONNECTS,6L);
    a.setSharedMulti(sharedMulti);
    b.setSharedMulti(sharedMulti);
    c.setSharedMulti(sharedMulti);
   }
  }
 }
 void pumpMulti(){
  if(!sharedMulti)return;
  int running=0;
  curl_multi_perform(sharedMulti,&running);
  int pending=0;CURLMsg *msg=nullptr;
  while((msg=curl_multi_info_read(sharedMulti,&pending))){
   if(msg->msg!=CURLMSG_DONE)continue;
   if(a.h==msg->easy_handle){a.completed=true;a.completedRc=msg->data.result;}
   else if(b.h==msg->easy_handle){b.completed=true;b.completedRc=msg->data.result;}
   else if(c.h==msg->easy_handle){c.completed=true;c.completedRc=msg->data.result;}
  }
 }
 Covers12():a(retries),b(retries),c(retries){a.worker=b.worker=c.worker=&worker;}
 void clear(){a.clear();b.clear();c.clear();writer.pump(true);flushMetrics();}
 ~Covers12(){clear();if(sharedMulti){curl_multi_cleanup(sharedMulti);sharedMulti=nullptr;}}
 bool tick(Network&net,bool home,bool katana,bool remanga=false,bool mangalib=false){
  writer.pump();
  ensureMulti();
  pumpMulti();
  auto active=[](const Loader&l){return l.h||l.queued||l.decoding?l.key:string();};
  bool changed=a.tick(net,home&&!freshP,false,active(b),active(c),b.decoding||c.decoding);
  if(a.attempted.count("@")&&!a.h)freshP=true;
  changed|=b.tick(net,false,katana&&!freshK,active(a),active(c),a.decoding||c.decoding);
  if(b.attempted.count("@K")&&!b.h)freshK=true;
  if(!active(c).empty()||visible.size()>=3||(remanga&&!freshR)||(mangalib&&!freshM))
   changed|=c.tick(net,false,false,active(a),active(b),a.decoding||b.decoding,remanga&&!freshR,mangalib&&!freshM);
  if(c.attempted.count("@R")&&!c.h)freshR=true;
  if(c.attempted.count("@M")&&!c.h)freshM=true;
  return changed;
 }
};
bool recoverLocalCover(const string &file){
 string u=owner(file);cacheRead(u);if(!artFor(u).empty())return false;
 std::vector<CbzPageEntry> entries;std::vector<unsigned char> bytes;
 string full=paths::GetBookDir()+"/"+file;
 if(!IndexCbzArchiveEntries(full,&entries)||entries.empty()||!ReadCbzArchiveEntryBytes(full,entries.front(),&bytes,policy::kMaxResponseBytes))return false;
 if(bytes.size()<=policy::kMaxCoverBytes && (bytes.size()<8 || memcmp(bytes.data()+4,"ftyp",4)) && decodeCoverBytes(u,bytes.data(),bytes.size(),true))return true;
 CbzDecodedPage page; CbzBitmap small;
 if(!DecodeCbzPageImage(bytes,0,policy::kThumbWidth,policy::kThumbHeight,&page)||
    !ScaleCbzBitmap(page.source_bitmap,policy::kThumbWidth,policy::kThumbHeight,true,&small))return false;
 Pixels pix(policy::kThumbBytes);
 for(size_t i=0;i<small.pixels.size();++i){unsigned v=small.pixels[i];pix[i*3]=((v>>11)&31)*255/31;pix[i*3+1]=((v>>5)&63)*255/63;pix[i*3+2]=(v&31)*255/31;}
 writeThumbAtomic(thumb(u),pix);makeRoomForArt(u);art[u]=move(pix);return true;
}
void box(Canvas&c,int x,int y,int w,int h,int color,int r=4){
 c.rect(x+r,y,w-2*r,h,color);
 for(int i=0;i<r;i++){int j=(r-i)*(r-i)/(r+1);c.rect(x+i,y+j,1,h-2*j,color);c.rect(x+w-i-1,y+j,1,h-2*j,color);}
}
Progress12 readProgress(const string &file){
 Progress12 p;p.file=file;
 if(file.empty())return p;
 auto v=load("page"+idof(file));
 // 3 lines: legacy marker. 4 lines: marker + save stamp (R08E3).
 unsigned long long n=0,total=0,stamp=0;
 if(parsePageRows15(v,"page"+idof(file),n,total,stamp)&&v[0]==file){
  p.page=(int)n;p.count=(int)total;
 }
 return p;
}
map<string,string> localLabels;
map<string,pair<string,Progress12>> progressLabels;
const pair<string,Progress12>& label12(const string &u){
 auto &out=progressLabels[u];if(!out.second.file.empty())return out;
 string file=u;
 if(localLabels.count(u)){file=localLabels.at(u);out.first="SD";}
 else if(starts(u,"https://")){
  auto mark=load("resume"+idof(u));
  if(mark.size()>=2&&mark[0]==u){
   file="Online - "+mark[1];
   if(mark.size()>2)out.first="Cap. "+num(mark[2]).substr(0,12);
  }else{out.second.file=u;return out;}
 }
 out.second=readProgress(file);
 if(out.second.page>=0)out.first+="  Pag. "+to_string(out.second.page+1)+"/"+to_string(out.second.count);
 return out;
}
void cover(Canvas&c,string s,int x,int y,int w,int h,bool focus=false){
 string u=owner(s);visible.push_back(u);cacheRead(u);const auto&p=artFor(u);
 if(focus)box(c,x-3,y-3,w+6,h+6,nocturne_theme::Tone(red));
 box(c,x,y,w,h,0x202020);
 if(p.size()<92u*130u*3u){
  c.rect(x,y,w,h,0x191920);
  for(int j=0;j<h;++j)c.rect(x+w-1-j*w/(h*2),y+j,1+j*w/(h*2),1,nocturne_theme::Tone(0x2a1420));
  c.mark(x+6,y+8,min(w/3,20));
  string title=titleOf(u);
  if(w>44)for(int i=0;i<3&&i*7<(int)title.size();i++)
   c.type(x+4,y+h-48+i*14,title.substr(i*7,7),white,ink::small,x+w-2);
  return;
 }
 if(w>0&&h>0&&c.ready()){
  int srcRow[240];
  const int jEnd=min(240,min(h,240-y));
  const int jStart=max(0,-y);
  for(int j=jStart;j<jEnd;j++)srcRow[j]=(j*130/h)*92*3;
  for(int i=0;i<w;i++){
   const int px=x+i;
   if(px<0||px>=c.w)continue;
   const int sx=(i*92/w)*3;
   u8*d=c.column(px,y+jEnd-1,jEnd-jStart);if(!d)continue;
   for(int j=jEnd-1;j>=jStart;--j,d+=3){
    const int a=srcRow[j]+sx;
    d[0]=p[a+2];d[1]=p[a+1];d[2]=p[a];
   }
  }
 }
 const auto &progress=label12(s).second;
 if(progress.count>0){c.rect(x,y+h-3,w,3,0x151515);c.rect(x,y+h-3,max(1,w*(progress.page+1)/progress.count),3,nocturne_theme::Tone(red));}
}
List tabs={"Inicio","Buscar","Historial","SD","Ajustes"};
void lines(Canvas&c,int x,int y,string text,const ink::Font &font,int width,int count,int step,int color){
 for(int i=0;i<count && !text.empty();i++){
  size_t end=0,space=0;int used=0;
  while(end<text.size()){
   size_t next=end;unsigned cp=Canvas::nextCodepoint(text,next);
   const int adv=font.advance[Canvas::glyphIndex(cp)];
   if(used+adv>width)break;
   used+=adv;
   if(cp==' ')space=end;
   end=next;
  }
  if(end<text.size() && space>0)end=space;
  if(!end)break;
  c.type(x,y,text.substr(0,end),color,font,x+width);
  text=trimCopy(text.substr(end));y+=step;
 }
}
#include "manga_nocturne_menu.inc"
// Host timings cannot prove real Old/New 3DS performance. Record only
// the menu's native paint interval when debug logs are explicitly enabled;
// no reader path changes, no per-frame SD flush, no mallinfo except summaries.
struct NVUiMetrics {unsigned n=0,maxMs=0,samples[32]={};uint64_t total=0;};
static NVUiMetrics nvUiMetrics[6];
static void nvRecordUiPaint(int context,uint32_t start){
 if(!audit19::logging23()||context<0||context>=6)return;
 auto &m=nvUiMetrics[context];unsigned ms=nvNow()-start;
 m.samples[m.n++]=ms;m.maxMs=max(m.maxMs,ms);m.total+=ms;
 if(m.n>=32){
  std::sort(m.samples,m.samples+m.n);
  audit19::httpf("nocturne_ui context=%d frames=%u paint_total_ms=%llu paint_max_ms=%u heap_kib=%llu median_ms=%u p95_ms=%u motion=%d\n",
   context,m.n,(unsigned long long)m.total,m.maxMs,(unsigned long long)dlHeapUsedKiB(),m.samples[m.n/2],m.samples[(m.n*95+99)/100-1],nvMotion());
  m=NVUiMetrics();
 }
}
void present(){if(stop||!aptMainLoop()){stop=true;return;}gfxFlushBuffers();gfxSwapBuffers();manga_reader::options().finishReturn();}
void gridPredict18(const string &,const string &,bool);
void gridCancel18();
bool gridBusy19();
// ---- R10-MULTIDOWNLOAD: persistent queue and sequential manager ----
// The queue stores only provider/chapter URLs (metadata, no page data). One
// global file keeps entries for several series; each series has its own rows.
enum class QueueRead03{Missing,Valid,Invalid};
static bool queueItemValid03(const multidownload::QueueItem&it);
static QueueRead03 readQueue03(const string&name,string&text,vector<multidownload::QueueItem>&out){const string file=path(name);if(!readAllText(file,text,(size_t)multidownload::kMaxQueueItems*2050+32)){struct stat st{};errno=0;return stat(file.c_str(),&st)!=0&&errno==ENOENT?QueueRead03::Missing:QueueRead03::Invalid;}if(!multidownload::DecodeQueueStrict(text,out))return QueueRead03::Invalid;for(const auto&it:out)if(!queueItemValid03(it))return QueueRead03::Invalid;return QueueRead03::Valid;}
static bool queueItemValid03(const multidownload::QueueItem&it){return multidownload::ValidQueueItem(it)&&providerOf(it.parent)&&series(it.parent,base(it.parent))&&providerOf(it.chapter)==providerOf(it.parent)&&chapterOf(it.chapter,it.parent);}
static bool queueReadForWrite03(vector<multidownload::QueueItem>&all,string&text,bool&primary){auto p=readQueue03("downqueue",text,all);primary=p==QueueRead03::Valid;if(primary)return true;if(p==QueueRead03::Invalid)return false;auto b=readQueue03("downqueue.old",text,all);return b==QueueRead03::Missing||b==QueueRead03::Valid;}
static bool replaceQueueForParent(const string &parent,const vector<multidownload::QueueItem> &remaining){
 vector<multidownload::QueueItem> all,out;string old;bool primary=false;if(!queueReadForWrite03(all,old,primary)||!multidownload::ReplaceParentStrict(all,parent,remaining,out))return false;
 for(const auto&it:out)if(!queueItemValid03(it))return false;
 const string text="M3QUEUE\t1\n"+multidownload::EncodeQueue(out);if(primary&&old==text)return true;
 persistDrainReturnMain();if(primary&&!fileMatchesText(path("downqueue"),old))return false;if(!primary&&fileExists(path("downqueue")))return false;
 return atomicReplace(path("downqueue"),text)&&fileMatchesText(path("downqueue"),text);
}
static vector<multidownload::QueueItem> loadQueueForParent(const string &parent,bool*unreadable=nullptr){
 if(unreadable)*unreadable=false;string text;vector<multidownload::QueueItem> all,out;bool primary=false;if(!queueReadForWrite03(all,text,primary)){if(unreadable)*unreadable=true;return {};}
 for(const auto&it:all)if(it.parent==parent&&queueItemValid03(it))out.push_back(it);return out;
}
// A corrupt primary is never replaced automatically. A fully readable valid
// backup may be recovered on explicit request while keeping both original
// damaged bytes and the backup intact; a failed step cannot erase the backup.
static bool queueRecoveryData03(string&bad,string&good){
 vector<multidownload::QueueItem> discarded,backup;
 if(readQueue03("downqueue",bad,discarded)!=QueueRead03::Invalid||!fileMatchesText(path("downqueue"),bad)||readQueue03("downqueue.old",good,backup)!=QueueRead03::Valid)return false;
 for(const auto&it:backup)if(!queueItemValid03(it))return false;
 return true;
}
static bool recoverQueueBackup03(){
 string bad,good;if(!queueRecoveryData03(bad,good))return false;
 const string file=path("downqueue"),tmp=file+".recover",damaged=file+".corrupt";
 struct stat st{};errno=0;if(stat(damaged.c_str(),&st)==0||errno!=ENOENT)return false;
 errno=0;if(stat(tmp.c_str(),&st)==0){if(!S_ISREG(st.st_mode))return false;}else if(errno!=ENOENT)return false;
 persistDrainReturnMain();if(!fileMatchesText(file,bad)||!fileMatchesText(file+".old",good))return false;
 if(!writeSyncedText(tmp,good)||!fileMatchesText(tmp,good))return false;
 if(rename(file.c_str(),damaged.c_str())!=0){remove(tmp.c_str());return false;}
 if(rename(tmp.c_str(),file.c_str())!=0){rename(damaged.c_str(),file.c_str());remove(tmp.c_str());return false;}
 return fileMatchesText(file,good)&&fileMatchesText(file+".old",good)&&fileMatchesText(damaged,bad);
}
static bool queueWarningShown03=false;
static bool querySdFree(uint64_t &freeBytes,uint64_t &totalBytes){
 freeBytes=0;totalBytes=0;
#ifdef __3DS__
 return sd_space_query::Query(&freeBytes,&totalBytes);
#else
 return false;
#endif
}
static unsigned long long queueFreeKiB(uint64_t freeBytes){return (unsigned long long)(freeBytes/1024ull);}
// R11-DOWNLOAD-FINAL: queue manager driving the bounded zero-seek pipeline.
// Saves ref<id> per chapter immediately, batches libraryV2 once per queue,
// avoids redundant cover recovery for the same series, dynamically adjusts
// free-space estimates, and releases the reusable write buffer on exit.
#if defined(MANGA_NETWORK_BUFFER_TEST)
// Deterministic host-only transfer fault injection: the actual queue state
// machine and rendering run normally; production always uses downloadImpl.
static DownloadResult (*testQueueAttempt03)()=nullptr;
#endif
static void runMultiDownload(Network &net,const string &parent,vector<multidownload::QueueItem> input){
 vector<multidownload::QueueItem> remaining;
 for(const auto &it:input){
  if(!queueItemValid03(it)||it.parent!=parent)continue;
  bool dup=false;for(const auto &r:remaining)if(r.chapter==it.chapter){dup=true;break;}
  if(!dup)remaining.push_back(it);
  if((int)remaining.size()>=multidownload::kMaxQueueItems)break;
 }
 if(remaining.empty())return;
 nvStart(V4Fx::Download);
 const int total=(int)remaining.size();
 const uint64_t queueStartMs=dlNowMs();
 cancel=false;downloadTouchCancel=true;
 uint64_t freeBytes=0,totalBytes=0;
 const bool spaceKnown=querySdFree(freeBytes,totalBytes);
 // At queue start require at least 1 chapter + 8 MiB safety reserve (do not
 // falsely reject valid multi-chapter downloads when average size is smaller).
 if(spaceKnown&&!download_pipeline::HasSpaceForSingleChapter(freeBytes,multidownload::kSpaceReserveBytes,multidownload::kEstimatedChapterBytes)){
  err=tr("Sin espacio en la SD para la cola.");
  audit19::httpf("download_queue event=space_fail free_kb=%llu need_kb=%llu\n",queueFreeKiB(freeBytes),(unsigned long long)(multidownload::QueueRequiredBytes(1)/1024ull));
  audit19::flushAll();
  downloadTouchCancel=false;cancel=false;
  notice(err);
  return;
 }
 if(!replaceQueueForParent(parent,remaining)){downloadTouchCancel=false;cancel=false;notice(tr("No se pudo guardar la cola. Comprueba la SD."));return;}
 const auto qcfg=download_pipeline::PipelineConfig::ForDevice(deviceNew3DS,providerLog(providerOf(parent)));
 audit19::httpf("download_queue event=start env=%s mode=%s in_flight=%d total=%d free_kb=%llu space_known=%d\n",
   deviceNew3DS?"new3ds":"old3ds",qcfg.useWriterThread?"pipe2":(qcfg.maxInFlight>1?"multi2":"seq"),
   qcfg.maxInFlight,total,queueFreeKiB(freeBytes),spaceKnown?1:0);
 int completed=0,failed=0,skipped=0,attemptsTotal=0;
 // R11C: queue-wide progress counters (R11C P1). Failed chapters are tracked
 // apart and never counted as downloaded; retries never duplicate progress.
 multidownload::ProgressState progress;
 progress.Reset(total);
 bool cancelledAll=false,spaceStop=false,queueWriteFailed=false;
 bool coverDoneForSeries=!artFor(parent).empty();
 uint64_t downloadedBytesTotal=0;
 uint64_t downloadedChapterCount=0;
 uint64_t totalLibMs=0,totalCoverMs=0;
 download_pipeline::QueueMultiPool queuePool;
 size_t i=0;
 while(i<remaining.size()&&aptMainLoop()&&!stop&&!queueWriteFailed){
  cancel=false;
  const multidownload::QueueItem item=remaining[i];
  const string file=filename(item.parent,item.chapter);
  const int currentIndex=min(total,completed+failed+1);
  if(downloadCompleteFile(file)){
   ++skipped;++completed;
   progress.CompleteChapter(true);
   haveFiles05=false;
   const uint64_t l0=dlNowMs();
   remember(file,item.parent,item.chapter,true);
   totalLibMs+=(dlNowMs()-l0);
   if(!coverDoneForSeries){
    const uint64_t c0=dlNowMs();
    if(recoverLocalCover(file)||!artFor(item.parent).empty())coverDoneForSeries=true;
    totalCoverMs+=(dlNowMs()-c0);
   }
   audit19::httpf("download_queue event=skip index=%d total=%d file_id=%08x\n",currentIndex,total,audit19::urlId(item.chapter));
   remaining.erase(remaining.begin()+(long)i);
   if(!replaceQueueForParent(parent,remaining))queueWriteFailed=true;
   continue;
  }
  uint64_t fb=0,tb=0;
  const uint64_t avgChBytes=downloadedChapterCount>0?(downloadedBytesTotal/downloadedChapterCount):0;
  const uint64_t estBytes=download_pipeline::DynamicChapterEstimateBytes(avgChBytes,multidownload::kEstimatedChapterBytes);
  if(querySdFree(fb,tb)&&!download_pipeline::HasSpaceForSingleChapter(fb,multidownload::kSpaceReserveBytes,estBytes)){
   err=tr("Sin espacio en la SD para la cola.");
   audit19::httpf("download_queue event=space_fail index=%d free_kb=%llu need_kb=%llu\n",
     currentIndex,queueFreeKiB(fb),(unsigned long long)((multidownload::kSpaceReserveBytes+estBytes)/1024ull));
   spaceStop=true;break;
  }
  DownloadProgressInfo info;
  info.active=true;info.parent=item.parent;info.chapterIndex=currentIndex;info.chapterTotal=total;
  info.progress=progress;info.progress.BeginChapter();
  bool done=false,chapterCancelled=false,permanent=false;
  int attempts=0;const u64 chapterStart=osGetTime();
  while(!done&&!chapterCancelled&&!permanent&&attempts<multidownload::kMaxChapterAttempts&&!stop&&aptMainLoop()){
   if(attempts>0){
    info.status=tr("Reintentando")+" "+to_string(attempts+1)+"/"+to_string(multidownload::kMaxChapterAttempts);
    downloadManagerFrame(info,file,0,0,0,0);
    const u64 until=osGetTime()+multidownload::RetryDelayMs(attempts);
    while(osGetTime()<until&&aptMainLoop()){
     gspWaitForVBlank();if(!aptMainLoop()){stop=true;break;}hidScanInput();const u32 keys=hidKeysDown();
     if(keys&KEY_B)cancel=true;
     if(keys&KEY_TOUCH){touchPosition t;hidTouchRead(&t);if(t.py>=204)cancel=true;}
     if(!aptMainLoop())stop=true;
     if(cancel||stop)break;
    }
    // APT may close between drawing the retry frame and entering the
    // delay loop. Its false loop condition alone did not set stop, so a
    // second transfer could start after the OS had requested exit.
    if(!aptMainLoop())stop=true;
    if(cancel||stop){chapterCancelled=true;break;}
   }
   cancel=false;
   info.status.clear();
#if defined(MANGA_NETWORK_BUFFER_TEST)
   DownloadResult res=testQueueAttempt03?testQueueAttempt03():downloadImpl(net,item.chapter,file,&info,item.parent,&queuePool);
#else
   DownloadResult res=downloadImpl(net,item.chapter,file,&info,item.parent,&queuePool);
#endif
   ++attempts;++attemptsTotal;
   if(res.ok){
    done=true;++completed;
    progress=info.progress;progress.CompleteChapter(false);
    downloadedBytesTotal+=res.bytes;
    ++downloadedChapterCount;
    haveFiles05=false;
    const uint64_t l0=dlNowMs();
    remember(file,item.parent,item.chapter,true);
    const uint64_t chLibMs=dlNowMs()-l0;
    totalLibMs+=chLibMs;
    uint64_t chCoverMs=0;
    if(!coverDoneForSeries){
     const uint64_t c0=dlNowMs();
     if(recoverLocalCover(file)||!artFor(item.parent).empty())coverDoneForSeries=true;
     chCoverMs=dlNowMs()-c0;
     totalCoverMs+=chCoverMs;
    }
    audit19::httpf("download_queue event=done index=%d total=%d pages=%d written=%d bytes=%llu attempts=%d ms=%llu lib_ms=%llu cover_ms=%llu file_id=%08x\n",
      currentIndex,total,res.pages,res.writtenPages,(unsigned long long)res.bytes,attempts,
      (unsigned long long)(osGetTime()-chapterStart),
      (unsigned long long)chLibMs,(unsigned long long)chCoverMs,
      audit19::urlId(item.chapter));
    remaining.erase(remaining.begin()+(long)i);
    if(!replaceQueueForParent(parent,remaining))queueWriteFailed=true;
    break;
   }
   if(res.cancelled||cancel||stop){chapterCancelled=true;break;}
   if(res.transient&&multidownload::CanRetryChapter(attempts,false)){
    audit19::httpf("download_queue event=retry index=%d attempt=%d\n",currentIndex,attempts+1);
    continue;
   }
   permanent=true;
  }
  if(!aptMainLoop())stop=true;
  cancel=false;
  if(done)continue;
  if(chapterCancelled||stop){
   progress=info.progress;progress.CancelChapter();
   cancelledAll=true;
   audit19::httpf("download_queue event=cancel index=%d remaining=%d completed=%d\n",currentIndex,(int)remaining.size(),completed);
   break;
  }
  if(permanent||attempts>=multidownload::kMaxChapterAttempts){
   ++failed;
   progress=info.progress;progress.FailChapter();
   audit19::httpf("download_queue event=failed index=%d total=%d attempts=%d reason=%s\n",currentIndex,total,attempts,tokenSafe(err).c_str());
   ++i;
   if(!replaceQueueForParent(parent,remaining))queueWriteFailed=true;
  }
 }
 // A false outer-loop condition also means OS closure. Persist remaining
 // queue items and release resources without entering a result dialog.
 if(!aptMainLoop())stop=true;
 queuePool.Reset(); // no cached page sockets while saving/showing the queue result
 // Flush batched unified library update ONCE at queue end and release writer buffer.
 const uint64_t lf0=dlNowMs();
 flushLibraryDownloads11();
 totalLibMs+=(dlNowMs()-lf0);
 releaseDownloadWriterBuffer();
 if(!queueWriteFailed&&!replaceQueueForParent(parent,remaining))queueWriteFailed=true;
 haveFiles05=false;
 const int left=(int)remaining.size();
 const uint64_t queueElapsedMs=dlNowMs()-queueStartMs;
 audit19::httpf("download_queue event=end completed=%d failed=%d skipped=%d pending=%d attempts=%d cancelled=%d space=%d bytes=%llu ms=%llu lib_ms=%llu cover_ms=%llu avg_kibs=%.1f\n",
   completed,failed,skipped,left,attemptsTotal,cancelledAll?1:0,spaceStop?1:0,
   (unsigned long long)downloadedBytesTotal,(unsigned long long)queueElapsedMs,
   (unsigned long long)totalLibMs,(unsigned long long)totalCoverMs,
   download_metrics::EffectiveKiBs(downloadedBytesTotal,queueElapsedMs));
 audit19::flushAll();
 downloadTouchCancel=false;
 if(!stop){
  cancel=false;
  if(queueWriteFailed)notice(tr("No se pudo guardar la cola. Comprueba la SD."));
  else if(spaceStop)notice(err);
  else if(cancelledAll)notice(tr("Cola pausada: se puede continuar."));
  else if(failed>0)notice(tr("Cola terminada con errores."));
  else if(completed>0){nvStart(V4Fx::Complete);notice(tr("Cola completada."));}
 }
}
#include "manga_nocturne_chapters.inc"
int chapterView(string parent,const List&chapters,int&pos,Network &net){
 if(stop||!aptMainLoop()){stop=true;return -1;}
 Covers12 covers;
 List downloaded=local();
 int count=chapters.size(),lastPos=-1;List saved=load("saved");
 if(count<=0)return -1;
 pos=max(0,min(count-1,pos));
 bool fav=find(saved.begin(),saved.end(),parent)!=saved.end();
 PaintAlternateMemo paintAlt;
 string altSource,sourceLine;
 auto refreshAlternate=[&](){
  altSource=reliableAlternateFor(parent);
  sourceLine=altSource.empty()?"["+providerLang(parent)+"] "+providerLabel(parent)
   :tr("Disponible en ")+providerLabel(parent)+tr(" y ")+providerLabel(altSource);
  paintAlt.Remember(parent,altSource);
 };
 refreshAlternate();
 multidownload::Selection sel;
 bool selecting=false,redraw=true;nvStart(V4Fx::Detail);
 int motionPos=pos;bool motionSelect=false;
 // The list changes only when this controller completes a download.
 // Avoid reconstructing filename/hash and crossing the SD index repeatedly
 // for the same 30 tiles during each visual transition.
 vector<int8_t> downloadedMemo((size_t)count,-1);
 uint64_t pendingRevision=0;
 int pendingCount=-1;
 auto isDownloaded=[&](int index){
   auto& value=downloadedMemo[(size_t)index];
   if(value<0)value=binary_search(downloaded.begin(),downloaded.end(),filename(parent,chapters[index]))?1:0;
   return value==1;
 };
 auto selectAllPending=[&](){
  vector<uint8_t> done((size_t)count,0);
  for(int i=0;i<count;i++)done[(size_t)i]=isDownloaded(i)?1:0;
  sel.SelectAllPending(done);
  redraw=true;
 };
 auto runSelectedQueue=[&](){
  vector<multidownload::QueueItem> queue;
  for(int i=0;i<count&&(int)queue.size()<multidownload::kMaxQueueItems;i++)if(sel.Selected(i)){
   multidownload::QueueItem item;item.parent=parent;item.chapter=chapters[i];queue.push_back(item);
  }
  selecting=false;sel.Clear();
  if(!queue.empty())runMultiDownload(net,parent,queue);
  refreshAlternate();
  downloaded=local();std::fill(downloadedMemo.begin(),downloadedMemo.end(),int8_t(-1));pendingCount=-1;lastPos=-1;redraw=true;
 };
 // Offer to continue an interrupted queue for this series (no auto-start).
 {
  bool invalidQueue=false;auto pendingQueued=loadQueueForParent(parent,&invalidQueue);
  if(invalidQueue&&!queueWarningShown03){
   queueWarningShown03=true;string bad,good;
   if(queueRecoveryData03(bad,good)){
    int choice=0;const int selected=pick(tr("Cola danada"),{tr("Cancelar"),tr("Recuperar copia")},choice,"A Elegir / B Volver",tr("Se conservara el archivo danado"));
    if(selected==1){if(recoverQueueBackup03())pendingQueued=loadQueueForParent(parent);else notice(tr("No se pudo recuperar la cola."));}
   }else notice(tr("No se pudo leer la cola. Comprueba la SD."));
  }
  if(!pendingQueued.empty()){
   int choice=0;
   const int c=pick(tr("Continuar descarga interrumpida"),{tr("Reanudar"),tr("Descartar"),tr("Cancelar")},choice,"A Seleccionar / B Volver",titleOf(parent));
   if(c==0)runMultiDownload(net,parent,pendingQueued);
   else if(c==1){int confirm=0;if(pick(tr("Confirmar"),{tr("Cancelar"),tr("Descartar")},confirm,"A Elegir / B Volver",titleOf(parent))==1){vector<multidownload::QueueItem> none;if(!replaceQueueForParent(parent,none))notice(tr("No se pudo guardar la cola. Comprueba la SD."));}}
   refreshAlternate();
   downloaded=local();std::fill(downloadedMemo.begin(),downloadedMemo.end(),int8_t(-1));pendingCount=-1;lastPos=-1;redraw=true;
  }
 }
 while(aptMainLoop()){
  int start=pos/30*30;
  if(pos!=motionPos){motionPos=pos;nvStart(selecting?V4Fx::Mark:V4Fx::Chapter);}
  if(selecting!=motionSelect){motionSelect=selecting;nvStart(selecting?V4Fx::Mark:V4Fx::Back);}
  if(strip.update()||nvFrame()||nvBackgroundFrame())redraw=true;
  if(redraw||pos!=lastPos){
   const uint32_t nvPaintStart=nvNow();nvBeginVisible();
   if(selecting){
    info(parent,tr("Marcados: ")+to_string(sel.Count())+" / "+to_string(count),
      tr("A:Marcar X:Rango SELECT:Todo START:Nada Y:Iniciar B:Cancelar"),"","",-1,&paintAlt);
   }else{
    info(parent,"Cap. "+num(chapters[pos]),sourceLine+(altSource.empty()?"   X Guardar":"   SELECT Cambiar fuente"),"A Leer","",-1,&paintAlt);
   }
   if(selecting&&(pendingCount<0||pendingRevision!=sel.Revision())){
    pendingCount=0;pendingRevision=sel.Revision();
    for(int i=0;i<count;++i)if(sel.Selected(i)&&!isDownloaded(i))++pendingCount;
   }
   Canvas b(GFX_BOTTOM);
   nvChapterPanel(b,nvTitle(parent),providerLabel(parent),altSource.empty()?"":providerLabel(altSource),chapters,pos,selecting,fav,sel,isDownloaded,selecting?pendingCount:-1);
   nvFinishVisible();nvRecordUiPaint(5,nvPaintStart);present();lastPos=pos;redraw=false;
  }
  if(stop||!aptMainLoop()){gridCancel18();stop=true;return -1;}
  gspWaitForVBlank();if(!aptMainLoop()){gridCancel18();stop=true;return -1;}
  hidScanInput();u32 k=hidKeysDown(),r=k|hidKeysDownRepeat();
  if(selecting){
   if(k&KEY_B){selecting=false;sel.Clear();gridCancel18();redraw=true;continue;}
   if(k&KEY_START){sel.Clear();redraw=true;continue;}
   if(k&KEY_SELECT){selectAllPending();continue;}
   if(k&KEY_X){
    if(sel.HasAnchor()){sel.SelectRange(sel.Anchor(),pos);sel.ClearAnchor();}
    else sel.SetAnchor(pos);
    redraw=true;continue;
   }
   if(k&KEY_A){sel.Toggle(pos);nvStart(V4Fx::Mark);redraw=true;continue;}
   if(k&KEY_Y){
    if(sel.Count()<=0){notice(tr("Ningun capitulo seleccionado."));redraw=true;continue;}
    gridCancel18();runSelectedQueue();continue;
   }
   if(k&KEY_TOUCH){
    touchPosition t;hidTouchRead(&t);int x=t.px,y=t.py;
    if(y<30){if(x<40){selecting=false;sel.Clear();gridCancel18();redraw=true;}continue;}
    if(y>=33&&y<64)continue; // source box is disabled while selecting
    if(y>=212){
     if(x<83){if(sel.HasAnchor()){sel.SelectRange(sel.Anchor(),pos);sel.ClearAnchor();}else sel.SetAnchor(pos);redraw=true;}
     else if(x<159){selectAllPending();}
     else if(x<235){sel.Clear();redraw=true;}
     else if(sel.Count()>0){gridCancel18();runSelectedQueue();}
     else{notice(tr("Ningun capitulo seleccionado."));redraw=true;}
     continue;
    }
    if(y>=78&&y<208&&x>=9&&x<315){
     int n=start+(y-78)/26*6+(x-9)/51;
     if(n<count){
      if(sel.HasAnchor()){sel.SelectRange(sel.Anchor(),n);sel.ClearAnchor();pos=n;}
      else{pos=n;sel.Toggle(n);}
      redraw=true;
     }
    }
    continue;
   }
   const int oldPos=pos;
   pos=max(0,min(count-1,pos+!!(r&KEY_RIGHT)-!!(r&KEY_LEFT)+6*(!!(r&KEY_DOWN)-!!(r&KEY_UP))+30*(!!(r&KEY_R)-!!(r&KEY_L))));
   if(pos!=oldPos)redraw=true;
   continue;
  }
  if(nvExitPressed(k)){if(nvConfirmExit()){gridCancel18();stop=true;return -1;}redraw=true;continue;}if(k&KEY_B){gridCancel18();return -1;}
  if((k&KEY_SELECT)&&!reliableAlternateFor(parent).empty()){gridCancel18();return -5;}
  if(k&KEY_X){gridCancel18();return -2;}
  if(k&KEY_Y){
   gridCancel18();const u32 holdStart=osGetTime();bool longPress=false;
   while(aptMainLoop()){
    gspWaitForVBlank();if(!aptMainLoop()){stop=true;break;}hidScanInput();
    if(!(hidKeysHeld()&KEY_Y))break;
    if(osGetTime()-holdStart>=400){longPress=true;break;}
   }
   if(!aptMainLoop()){stop=true;return -1;}
   if(longPress){selecting=true;sel.Reset(count);sel.Toggle(pos);redraw=true;continue;}
   return -3;
  }
  if(k&KEY_A){audit19::begin("grid");return pos;}
  if(k&KEY_TOUCH){touchPosition t;hidTouchRead(&t);int x=t.px,y=t.py;
   if(y<30&&x<40){gridCancel18();return -1;}
   if(y<30&&x>=230){gridCancel18();return -2;}
   if(y>=33&&y<64&&!reliableAlternateFor(parent).empty()){gridCancel18();return -5;}
   if(y>=212){
    if(x>=218){gridCancel18();selecting=true;sel.Reset(count);sel.Toggle(pos);redraw=true;continue;}
    if(x>=116&&x<216){gridCancel18();return -3;}
    if(x<114){audit19::begin("grid");return pos;}
    continue;
   }
   if(y>=78&&y<208&&x>=9&&x<315){int n=start+(y-78)/26*6+(x-9)/51;if(n==pos){audit19::begin("grid");return pos;}if(n<count)pos=n;redraw=true;}
  }
  pos=max(0,min(count-1,pos+!!(r&KEY_RIGHT)-!!(r&KEY_LEFT)+6*(!!(r&KEY_DOWN)-!!(r&KEY_UP))+30*(!!(r&KEY_R)-!!(r&KEY_L))));
  gridPredict18(parent,chapters[pos],isDownloaded(pos));
  if(!gridBusy19()&&covers.tick(net,false,false)){redraw=true;}
 }
 stop=true;return -1;
}
