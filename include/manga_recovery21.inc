// One bounded repair pass, never auto-select the first entry of a refreshed list.
string seriesKey(const string&);
extern List results;
string number21(const string &url){
 string n=num(url);
 if(n.empty()||n.size()>18||n.find_first_not_of("0123456789.")!=string::npos||
    n.front()=='.'||n.back()=='.'||count(n.begin(),n.end(),'.')>1)return "";
 if(n.find('.')!=string::npos){
  while(n.back()=='0')n.pop_back();
  if(n.back()=='.')n.pop_back();
 }
 while(n.size()>1&&n[0]=='0'&&n[1]!='.')n.erase(0,1);
 return n;
}
struct Repair21 {string parent,chapter; List chapters,urls; int pos=-1; char provider=0; bool ambiguous=false;};
string reliableAlternateFor(const string&);
string alternate21(const string &parent,const List &known){
 // R08E1: a reliable unified pair wins over slug guessing, so works with a
 // different slug on each provider still recover on the alternate source.
 const string linked=reliableAlternateFor(parent);
 if(!linked.empty()&&providerOf(linked)!=providerOf(parent)&&
    locale::ProviderAllowed(contentLanguage,providerOf(linked))&&
    series(linked,base(linked)))return linked;
 const auto key=seriesKey(parent);if(key.empty())return "";
 string found;
 for(const auto &u:known)if(providerOf(u)!=providerOf(parent)&&
    locale::ProviderAllowed(contentLanguage,providerOf(u))&&seriesKey(u)==key){
  if(!found.empty()&&found!=u)return "";
  found=u;
 }
 return found;
}
string identity22(string key){
 if(key=="takopi-s-original-sin"||key=="takopis-original-sin"||
    key=="takopii-no-genzai"||key=="takopi-no-genzai")return "takopi";
 return key;
}
inline List otherProviders22(const string&parent){
 const char p=providerOf(parent);
 if(!locale::ProviderAllowed(contentLanguage,p))return {};
 return locale::ProvidersExcept(contentLanguage,p);
}
template<class Client>
string discover22(Client &net,const string &parent,u64 end){
 const string key=identity22(seriesKey(parent));
 if(key.empty()||cancel||stop||remaining20(end,osGetTime())<350)return "";
 string q=key;
 for(char &c:q)if(c=='-')c=' ';
 // Collapse provider-style double spaces so queries stay readable.
 while(q.find("  ")!=string::npos)q.replace(q.find("  "),2," ");
 if(q.empty())return "";
 for(const auto &b:otherProviders22(parent)){
  if(cancel||stop||remaining20(end,osGetTime())<350)break;
  string html,finalUrl;
  audit19::eventf("fallback_search",-1,"provider=%c",providerOf(b));
  if(!searchProvider(net,b,q,html,finalUrl,9L,end))continue;
  if(!finalUrl.empty()&&finalUrl.back()=='/')finalUrl.pop_back();
  List candidates;
  if(series(finalUrl,b))candidates.push_back(finalUrl+(b==L?"/":""));
  else if(b==RSITE){
   vector<RemangaCard> cards;remangaParseCards(html,cards);
   for(const auto &card:cards)candidates.push_back(card.url);
  }else if(b==MSITE){
   vector<MangaLibCard> cards;mangaLibParseCards(html,cards);
   for(const auto &card:cards)candidates.push_back(card.url);
  }else candidates=links(html,b);
  string found;
  for(const auto &candidate:candidates){
   if(!locale::ProviderAllowed(contentLanguage,providerOf(candidate)))continue;
   if(identity22(seriesKey(candidate))!=key)continue;
   if(!found.empty()&&found!=candidate)return "";
   found=candidate;
  }
  if(!found.empty())return found;
 }
 return "";
}
template<class Client>
bool repair21(Client &net,const string &parent,const string &old,const Progress12 &saved,
              u64 deadline,const List &known,Repair21 &out,bool offline=false,bool offerRestart=false){
 const string wanted=number21(old);
 if(wanted.empty()||!series(parent,base(parent)))return false;
 string alt=alternate21(parent,known);
 int same=0;
 if(alt.empty())for(const auto &item:known)
  if(providerOf(item)!=providerOf(parent)&&
     locale::ProviderAllowed(contentLanguage,providerOf(item))&&seriesKey(item)==seriesKey(parent))++same;
 for(int pass=offline?1:0;pass<2;++pass){
  if(pass&&alt.empty()&&!same)alt=discover22(net,parent,deadline);
  const string &u=pass?alt:parent;
  if(u.empty()||cancel||stop||remaining20(deadline,osGetTime())<350)break;
  const u64 end=(!pass)?min<u64>(deadline,osGetTime()+2000):deadline;
  string html;
  audit19::eventf("repair_series",saved.page,"provider=%c chapter=%s alt=%d",providerOf(u),wanted.c_str(),pass);
  if(!net.get(u,html,"",nullptr,9L,end))continue;
  auto list=fetchChapters(net,u,html,end,9L);int match=-1;
  // R08E: chapter correspondence uses numbered/volume/tag/part keys and
  // refuses ambiguous matches; list position is never used. Falls back to the
  // legacy number rule only when the old key cannot be parsed.
  const chap::Key wantedKey=chap::Parse(old);
  if(wantedKey.kind!=chap::Kind::Unknown&&!list.empty()){
   List keys;vector<chap::Key> parsed;keys.reserve(list.size());parsed.reserve(list.size());
   for(const auto&c:list){keys.push_back(c);parsed.push_back(chap::Parse(c));}
   const int idx=chap::FindEquivalent(parsed,wantedKey);
   if(idx==-2){
    audit19::eventf("repair_reject",saved.page,"reason=ambiguous provider=%c alt=%d",providerOf(u),pass);
    continue;
   }
   if(idx>=0)match=idx;
   else {
    // Legacy providers without structured keys may still match by number.
    for(size_t i=0;i<list.size();++i)if(number21(list[i])==wanted){
     if(match!=-1){match=-2;break;}match=(int)i;
    }
    if(match==-2)audit19::eventf("repair_reject",saved.page,"reason=ambiguous provider=%c alt=%d",providerOf(u),pass);
   }
  }else{
   for(size_t i=0;i<list.size();++i)if(number21(list[i])==wanted){
    if(match!=-1){match=-2;break;}match=(int)i;
   }
  }
  if(match<0||stop||cancel){if(match==-1)audit19::eventf("repair_reject",saved.page,"reason=missing provider=%c alt=%d",providerOf(u),pass);continue;}
  string next=list[match];
  if(next==old)continue;
  if(remaining20(end,osGetTime())<250||!net.get(next,html,"",nullptr,9L,end))continue;
  auto imgs=fetchPages(net,next,html,end,9L);
  if(cancel||stop||imgs.empty()||imgs.size()>policy::kMaxPages)continue;
  if(saved.page>=0&&!(pass&&saved.page==0)&&!usableBookmark19(saved.page,saved.count,(int)imgs.size())){
   audit19::eventf("repair_count_mismatch",saved.page,"old=%d new=%d",saved.count,(int)imgs.size());
   if(!pass||!offerRestart)continue;
  }
  if(pass||next!=old){
   auto own=readProgress("Online - "+filename(u,next));
   if(own.page>=0&&(own.page!=saved.page||own.count!=saved.count))continue;
  }
  out.parent=u;out.chapter=next;out.chapters=move(list);out.urls=move(imgs);out.pos=match;
  out.provider=providerOf(u);
  audit19::eventf("repair_ok",saved.page,"provider=%c chapter=%s alt=%d reason=%s",providerOf(u),wanted.c_str(),pass,pass?"alternate":"same-source");
  return true;
 }
 return false;
}
