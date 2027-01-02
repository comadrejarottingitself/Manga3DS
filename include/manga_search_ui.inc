// R08E2 unified progressive search engine for the ORIGINAL search grid.
// No second search screen exists: the menu tab 1 draws results with the same
// cover()/Loader widgets as R08D while this runner polls both providers of the
// selected content language with curl_multi and feeds suni::UnifiedSearch.
struct UnifiedChannel {
 suni::ProviderPlan plan;
 CURL *h=nullptr;
 curl_slist *headers=nullptr;
 string body,finalUrl,postBody;
 bool done=false,ok=false,parseOk=true;
 long status=0;
 CURLcode rc=CURLE_OK;
 u64 started=0;
};
static size_t usReceive(char*ptr,size_t size,size_t n,void*data){
 string&s=*(string*)data;
 if(!policy::WithinResponseLimit(s,size,n,policy::kMaxResponseBytes))return 0;
 const size_t bytes=size*n;
 if(!network_buffer_guard::Allow(s.capacity(),s.size()+bytes,policy::kMaxResponseBytes,true))return 0;
 s.append(ptr,bytes);return bytes;
}
static int usProgress(void*,curl_off_t,curl_off_t,curl_off_t,curl_off_t){
 if(!aptMainLoop())stop=true;
 return stop||cancel;
}
static string usEncode(const string&s){
 static const char*h="0123456789ABCDEF";string out;
 for(unsigned char c:s){
  if(isalnum(c)||c=='-'||c=='_'||c=='.'||c=='~')out+=(char)c;
  else{out+='%';out+=h[c>>4];out+=h[c&15];}
 }
 return out;
}
static string usSearchUrl(char p,const string&query){
 const string q=usEncode(query);
 if(p=='R')return string(RAPI)+"/api/v2/search/?query="+q+"&page=1&count=30";
 if(p=='M')return string(MAPI)+"/api/manga?q="+q+"&page=1";
 if(p=='K')return K+"/page/1?search="+q+"&search_by=m_name";
 if(p=='P')return P+"/search?q="+q;
 if(p=='L')return L+"/manga/?q="+q;
 return I+"/manga/getMangasConsultResult";
}
static void usCloseChannel(UnifiedChannel &ch,CURLM *m){
 if(ch.h){if(m)curl_multi_remove_handle(m,ch.h);curl_easy_cleanup(ch.h);ch.h=nullptr;}
 if(ch.headers){curl_slist_free_all(ch.headers);ch.headers=nullptr;}
}
static bool usStartChannel(Network &net,UnifiedChannel &ch,CURLM *m,const string&query){
 if(!net.init())return false;
 ch.h=curl_easy_duphandle(net.h);
 if(!ch.h)return false;
 const char p=ch.plan.provider;
 const string url=usSearchUrl(p,query);
 ch.started=osGetTime();
 curl_easy_setopt(ch.h,CURLOPT_URL,url.c_str());
 if(p=='I'){
  ch.postBody=inmangaSearchBody(query);
  ch.body.clear();
  ch.headers=curl_slist_append(ch.headers,"Content-Type: application/json");
  curl_easy_setopt(ch.h,CURLOPT_HTTPHEADER,ch.headers);
  curl_easy_setopt(ch.h,CURLOPT_POST,1L);
  curl_easy_setopt(ch.h,CURLOPT_POSTFIELDS,ch.postBody.c_str());
  curl_easy_setopt(ch.h,CURLOPT_POSTFIELDSIZE,(long)ch.postBody.size());
 }else{
  ch.postBody.clear();
  curl_easy_setopt(ch.h,CURLOPT_POST,0L);
  curl_easy_setopt(ch.h,CURLOPT_HTTPGET,1L);
 }
 if(p=='R')curl_easy_setopt(ch.h,CURLOPT_REFERER,RSITE.c_str());
 else if(p=='M')curl_easy_setopt(ch.h,CURLOPT_REFERER,MSITE.c_str());
 else if(p=='I')curl_easy_setopt(ch.h,CURLOPT_REFERER,(string(I)+"/manga/consult").c_str());
 curl_easy_setopt(ch.h,CURLOPT_WRITEFUNCTION,usReceive);
 curl_easy_setopt(ch.h,CURLOPT_WRITEDATA,&ch.body);
 curl_easy_setopt(ch.h,CURLOPT_XFERINFOFUNCTION,usProgress);
 curl_easy_setopt(ch.h,CURLOPT_NOPROGRESS,0L);
 curl_easy_setopt(ch.h,CURLOPT_CONNECTTIMEOUT,8L);
 curl_easy_setopt(ch.h,CURLOPT_TIMEOUT,12L);
 curl_easy_setopt(ch.h,CURLOPT_DNS_CACHE_TIMEOUT,300L);
 curl_easy_setopt(ch.h,CURLOPT_BUFFERSIZE,65536L);
 curl_easy_setopt(ch.h,CURLOPT_NOSIGNAL,1L);
 manga_online::AttachShare(ch.h);
 if(curl_multi_add_handle(m,ch.h)!=CURLM_OK){usCloseChannel(ch,nullptr);return false;}
 return true;
}
// Strips tags and decodes the few entities used by result cards.
static string usPlain(string s){
 string out;bool tag=false;
 for(size_t i=0;i<s.size();++i){
  char c=s[i];
  if(c=='<'){tag=true;continue;}
  if(c=='>'){tag=false;out+=' ';continue;}
  if(!tag)out+=c;
 }
 auto rep=[&](const char*from,const char*to){
  const size_t n=strlen(from);size_t p=0;
  while((p=out.find(from,p))!=string::npos){out.replace(p,n,to);p+=strlen(to);}
 };
 rep("&amp;","&");rep("&quot;","\"");rep("&#039;","'");rep("&#39;","'");
 rep("&lt;","<");rep("&gt;",">");rep("&nbsp;"," ");rep("&#8217;","'");
 string clean;bool sp=false;
 for(unsigned char c:out){
  if(c=='\r'||c=='\n'||c=='\t'||c==' '){if(!clean.empty())sp=true;continue;}
  if(sp){clean+=' ';sp=false;}
  if(c>=32)clean+=(char)c;
 }
 while(!clean.empty()&&clean.back()==' ')clean.pop_back();
 return clean.size()>140?clean.substr(0,140):clean;
}
// Single-pass anchor index: extracts the best visible title for every series
// URL in `html` in one scan instead of rescanning the full HTML per card.
static map<string,string> usBuildTitleMap(const string&html,const string&b){
 map<string,pair<string,int>> best;
 size_t pos=0;
 while((pos=findTagCI(html,"a",pos))!=string::npos){
  size_t end=tagEnd(html,pos);
  if(end==string::npos)break;
  const string tag=html.substr(pos,end-pos);
  string href=attr(tag,"href");
  pos=end+1;
  if(href.empty())continue;
  if(starts(href,"/"))href=b+href;
  else if(starts(href,"//"))href="https:"+href;
  if(!starts(href,"https://"))href=b+"/"+href;
  const string key=withoutSlash(href);
  string block=html.substr(end+1,min<size_t>(html.size()-end-1,600));
  const size_t close=block.find("</a");
  if(close!=string::npos)block.resize(close);
  string t=usPlain(block);
  if(t.empty()||t.find_first_not_of(" ")==string::npos)continue;
  string cls=attr(tag,"class");
  for(char&c:cls)c=(char)tolower((unsigned char)c);
  int score=0;
  if(cls.find("name")!=string::npos||cls.find("title")!=string::npos)score+=100;
  if(cls.find("cover")!=string::npos||cls.find("thumb")!=string::npos)score-=40;
  string low=t;for(char&c:low)c=(char)tolower((unsigned char)c);
  if(low=="manga"||low=="manhwa"||low=="manhua"||low=="novela"||low=="one shot")score-=80;
  score+=(int)min<size_t>(t.size(),60);
  // The reference only accepted score > -1 (bestScore starts at -1); keep
  // that threshold so penalized cover/thumb anchors still fall back to the
  // slug-derived title exactly as before.
  if(score<0)continue;
  auto it=best.find(key);
  if(it==best.end()||score>it->second.second)best[key]=make_pair(move(t),score);
 }
 map<string,string> out;
 for(auto &kv:best)out.emplace(kv.first,move(kv.second.first));
 return out;
}
static string usHtmlTitle(const string&html,const string&u,const string&b){
 auto titles=usBuildTitleMap(html,b);
 auto it=titles.find(withoutSlash(u));
 return it==titles.end()?"":it->second;
}
static string usFallbackTitle(const string&u){
 string t=pretty(uid::ProviderSlug(u));
 if(t.empty()||t.find_first_not_of("0123456789")==string::npos){
  string tail=pretty(last(withoutSlash(u)));
  if(!tail.empty()&&tail.find_first_not_of("0123456789")!=string::npos)t=tail;
 }
 return t;
}
static bool usParse(char prov,const string&body,const string&finalUrl,vector<suni::Item>&out,size_t limit=30){
 out.clear();out.reserve(limit);
 if(body.empty())return false;
 // Explicit provider key -> base. Never call base()/providerOf() with a key.
 const string b=baseOfProvider(prov);
 if(prov=='R'){
  vector<RemangaCard> cards;
  if(!remangaParseCards(body,cards))return false;
  for(const auto&c:cards){
   if(out.size()>=limit)break;
   suni::Item it;it.provider='R';it.url=c.url;it.cover=c.cover;
   it.title=c.title.empty()?usFallbackTitle(c.url):c.title;
   it.year=c.year;it.altTitle=c.altTitle;
   out.push_back(it);
  }
  return true;
 }
 if(prov=='M'){
  vector<MangaLibCard> cards;
  if(!mangaLibParseCards(body,cards))return false;
  for(const auto&c:cards){
   if(out.size()>=limit)break;
   suni::Item it;it.provider='M';it.url=c.url;it.cover=c.cover;
   it.title=c.title.empty()?usFallbackTitle(c.url):c.title;
   it.year=c.year;it.altTitle=c.altTitle;
   out.push_back(it);
  }
  return true;
 }
 // HTML providers (K, P, L, I): extract links, card titles and covers.
 discover(body,b);
 string clean=finalUrl;if(!clean.empty()&&clean.back()=='/')clean.pop_back();
 List urls;
 if(series(clean,b))urls.push_back(clean);
 else urls=links(body,b);
 // An explicit interstitial/challenge delivered as HTTP 200 is a provider
 // failure, not a successful empty search. Don't guess for ordinary HTML.
 if(urls.empty()&&((body.find("cf-chl-")!=string::npos&&body.find("Just a moment")!=string::npos)||
                  body.find("<title>Access denied</title>")!=string::npos))return false;
 const auto titleMap=usBuildTitleMap(body,b);
 string bodyFirstImg;
 bool bodyFirstImgComputed=false;
 for(const auto&u:urls){
  if(out.size()>=limit)break;
  suni::Item it;it.provider=prov;it.url=u;
  // Read the cover from the shared map without erasing it: the original
  // cache and any other consumer keep their entry.
  auto ci=images.find(u);
  if(ci==images.end())ci=images.find(withoutSlash(u));
  if(ci!=images.end())it.cover=ci->second;
  if(it.cover.empty()){
   if(!bodyFirstImgComputed){bodyFirstImg=firstImageUrl(body,b);bodyFirstImgComputed=true;}
   it.cover=bodyFirstImg;
  }
  auto ti=titleMap.find(withoutSlash(u));
  it.title=ti!=titleMap.end()?ti->second:usFallbackTitle(u);
  if(it.title.empty())it.title=usFallbackTitle(u);
  out.push_back(it);
 }
 return true;
}
// Progressive search runner used by the menu thread. It never draws: the menu
// keeps using the original tab 1 grid and cover scheduler.
struct UnifiedMenuSearch {
 suni::UnifiedSearch state;
 CURLM *m=nullptr;
 vector<UnifiedChannel> chans;
 uint32_t gen=0;
 u64 start=0,deadline=0;
 bool started=false,active=false,logged=false;
 bool timedOut=false;
 string query,anchorId;
 int outcome=0; // 0 ok, 1 cancelled
 ~UnifiedMenuSearch(){destroyPool();}
 // Keep CURLM alive across consecutive searches so TCP+TLS connections stay warm.
 void closeChannels(){
  for(auto &ch:chans)usCloseChannel(ch,m);
  chans.clear();
 }
 void destroyPool(){
  closeChannels();
  if(m){curl_multi_cleanup(m);m=nullptr;}
 }
 void closeMulti(){closeChannels();}
 bool begin(Network &net,const string&q){
  closeChannels();
  query=q;logged=false;timedOut=false;outcome=0;anchorId.clear();
  const auto plan=suni::PlanFor(contentLanguage);
  if(plan.empty())return false;
  start=osGetTime();
  gen=state.Begin(contentLanguage,q,start);
  deadline=start+(contentLanguage==Lang::Es?20000:12000);
  if(!m){
   m=curl_multi_init();
   if(m)curl_multi_setopt(m,CURLMOPT_MAXCONNECTS,4L);
  }
  if(!m){state.Cancel(start);return false;}
  chans.resize(plan.size());
  for(size_t i=0;i<plan.size();++i){
   chans[i].plan=plan[i];
   if(!usStartChannel(net,chans[i],m,q)){
    suni::Update u;u.kind=suni::Update::Failed;u.provider=plan[i].provider;
    u.generation=gen;u.error="init";state.Apply(u,osGetTime());
    suni::Update d;d.kind=suni::Update::Done;d.provider=plan[i].provider;d.generation=gen;
    state.Apply(d,osGetTime());
   }
  }
  active=true;started=true;
  return true;
 }
 bool poll(Network &net,bool &finished){
  (void)net;
  finished=false;
  if(!active||!m)return false;
  bool dirty=false;
  int running=0;curl_multi_perform(m,&running);
  int msgs=0;CURLMsg*msg=nullptr;
  while((msg=curl_multi_info_read(m,&msgs))){
   if(msg->msg!=CURLMSG_DONE)continue;
   for(auto &ch:chans){
    if(ch.h!=msg->easy_handle)continue;
    ch.rc=msg->data.result;
    ch.status=0;curl_easy_getinfo(ch.h,CURLINFO_RESPONSE_CODE,&ch.status);
    double dns=0,tcp=0,tls=0,first=0,total=0;long conns=0,redirs=0;
    curl_easy_getinfo(ch.h,CURLINFO_NAMELOOKUP_TIME,&dns);
    curl_easy_getinfo(ch.h,CURLINFO_CONNECT_TIME,&tcp);
    curl_easy_getinfo(ch.h,CURLINFO_APPCONNECT_TIME,&tls);
    curl_easy_getinfo(ch.h,CURLINFO_STARTTRANSFER_TIME,&first);
    curl_easy_getinfo(ch.h,CURLINFO_TOTAL_TIME,&total);
    curl_easy_getinfo(ch.h,CURLINFO_NUM_CONNECTS,&conns);
    curl_easy_getinfo(ch.h,CURLINFO_REDIRECT_COUNT,&redirs);
    manga_net::RecordHttp((uint64_t)ch.body.size(),conns,redirs,
      ch.rc==CURLE_OPERATION_TIMEDOUT,false,
      long(dns*1000),long(tcp*1000),long(tls*1000),long(first*1000),long(total*1000),
      ch.rc==CURLE_OK&&ch.status==200,ch.rc==CURLE_ABORTED_BY_CALLBACK);
    char*eff=nullptr;curl_easy_getinfo(ch.h,CURLINFO_EFFECTIVE_URL,&eff);
    if(eff)ch.finalUrl=eff;
    ch.done=true;
    const u64 now=osGetTime();
    const long ms=(long)(now>ch.started?now-ch.started:0);
    audit19::httpf("search_http provider=%c status=%ld curl=%d bytes=%lu dns_ms=%ld connect_ms=%ld tls_ms=%ld first_ms=%ld total_ms=%ld new=%ld redir=%ld\n",
      ch.plan.provider,ch.status,(int)ch.rc,(unsigned long)ch.body.size(),
      long(dns*1000),long(tcp*1000),long(tls*1000),long(first*1000),long(total*1000),conns,redirs);
    if(ch.rc==CURLE_OK&&ch.status==200){
     vector<suni::Item> items;
     const u64 parseStart=osGetTime();
     ch.parseOk=usParse(ch.plan.provider,ch.body,ch.finalUrl,items);
     manga_net::RecordParse((long)(osGetTime()-parseStart));
     suni::Update u;
     if(ch.parseOk){
      u.kind=suni::Update::Results;u.provider=ch.plan.provider;u.generation=gen;
      u.latencyMs=ms;u.items.swap(items);
     }else{
      u.kind=suni::Update::Failed;u.provider=ch.plan.provider;u.generation=gen;
      u.latencyMs=ms;u.error="parse";
     }
     vector<suni::Change> changes;
     state.Apply(u,now,&changes);
     state.ClaimAllCovers();
     for(const auto &c:changes)if(c.kind!=suni::Change::Unchanged)dirty=true;
    }else{
     suni::Update u;u.kind=suni::Update::Failed;u.provider=ch.plan.provider;
     u.generation=gen;u.latencyMs=ms;
     u.error=ch.rc!=CURLE_OK?curl_easy_strerror(ch.rc):("HTTP "+to_string(ch.status));
     vector<suni::Change> changes;
     state.Apply(u,now,&changes);
     state.ClaimAllCovers();
     for(const auto &c:changes)if(c.kind!=suni::Change::Unchanged)dirty=true;
    }
    suni::Update d;d.kind=suni::Update::Done;d.provider=ch.plan.provider;
    d.generation=gen;d.latencyMs=ms;state.Apply(d,now);
    usCloseChannel(ch,m);
   }
  }
  if(!state.Finished()&&osGetTime()>=deadline){
   timedOut=true;
   for(auto &ch:chans)if(!ch.done&&ch.h){
    suni::Update u;u.kind=suni::Update::Failed;u.provider=ch.plan.provider;
    u.generation=gen;u.error="deadline";
    vector<suni::Change> changes;
    state.Apply(u,osGetTime(),&changes);
    for(const auto &c:changes)if(c.kind!=suni::Change::Unchanged)dirty=true;
    suni::Update d;d.kind=suni::Update::Done;d.provider=ch.plan.provider;
    d.generation=gen;state.Apply(d,osGetTime());
    usCloseChannel(ch,m);ch.done=true;
   }
  }
  if(state.Finished()){finished=true;closeMulti();}
  return dirty;
 }
 string anchorAt(int index){
  const auto &entries=state.Entries();
  if(index<0||index>=(int)entries.size())return "";
  return entries[index].id;
 }
 void finishNow(){
  if(active&&!state.Finished())state.FinishNow(osGetTime());
  closeMulti();active=false;
 }
 void cancel(){
  if(active&&!state.Finished())state.Cancel(osGetTime());
  closeMulti();active=false;outcome=1;
 }
 void finishLog(){
  if(logged)return;logged=true;active=false;
  state.ClaimAllCovers();
  const auto &met=state.GetMetrics();
  string rej;
  for(const auto &kv:met.rejectReasons)
   if(kv.second>0){if(!rej.empty())rej+=",";rej+=kv.first+":"+to_string(kv.second);}
  string pm;
  for(const auto&kv:met.providerMs){
   if(!pm.empty())pm+=",";
   pm+=string(1,kv.first)+":"+to_string(kv.second);
  }
  string pe;
  for(const auto&kv:met.providerError){
   if(!pe.empty())pe+=",";
   pe+=string(1,kv.first)+":"+kv.second;
  }
  audit19::httpf("search_unified lang=%s ttfr_ms=%ld total_ms=%ld provider_ms=%s errors=%s results=%d grouped=%d rejected=%d reasons=%s stale=%d cancellations=%d covers_saved=%d outcome=%s\n",
   locale::Code(contentLanguage),met.ttfrMs,met.totalMs,pm.empty()?"-":pm.c_str(),
   pe.empty()?"-":pe.c_str(),met.providerResults,met.grouped,met.rejected,
   rej.empty()?"-":rej.c_str(),met.staleDropped,met.cancellations,
   met.coverDownloadsSaved,outcome==1?"cancelled":timedOut?"timeout":"ok");
 }
};
