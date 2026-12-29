#include "manga_settings_menu.h"
#include "manga_updater_ui.inc"
// Manga3DS browsing, based on the tab and shelf layout of Ani3DS (GPLv3).
#include "manga_third_party_ui.inc"
List results;
string sourceKey20(const string&);
List readAlternateLines(){
 List out;
 // Primary first; the backup is used only when the primary is missing or
 // unreadable, so verified associations survive an interrupted write.
 FILE*f=fopen(path("altPairs").c_str(),"r");
 if(!f)f=fopen(path("altPairs.old").c_str(),"r");
 if(!f)return out;
 char buf[1200];
 while(out.size()<1000&&fgets(buf,sizeof buf,f)){
  string line=buf;
  size_t e=line.find_first_of("\r\n");if(e!=string::npos)line.resize(e);
  if(line.find('\t')!=string::npos)out.push_back(line);
 }
 fclose(f);return out;
}
void loadSavedAlternates(){
 for(const auto &line:readAlternateLines()){
  size_t t=line.find('\t');
  if(t==string::npos)continue;
  const string a=line.substr(0,t),b=line.substr(t+1);
  if(suni::CompatiblePair(a,b)){unifiedAlternates[a]=b;unifiedAlternates[b]=a;}
 }
 reconcileProgressKeys();
}
void persistAlternates(){
 List v=readAlternateLines();
 set<string> have;
 for(const auto &x:v){
  size_t t=x.find('\t');
  if(t==string::npos)continue;
  string p=x.substr(0,t),q=x.substr(t+1);
  if(p>q)swap(p,q);
  have.insert(p+"\t"+q);
 }
 bool changed=false;
 for(const auto &kv:unifiedAlternates){
  if(kv.first>=kv.second)continue;
  string p=kv.first,q=kv.second;
  if(!suni::CompatiblePair(p,q))continue;
  if(p>q)swap(p,q);
  if(have.insert(p+"\t"+q).second){
   if(v.size()>=500)v.erase(v.begin());
   v.push_back(p+"\t"+q);changed=true;
  }
 }
 if(!changed)return;
 string text;for(const auto &x:v){text+=x;text+='\n';}
 if(!atomicReplace(path("altPairs"),text))
  audit19::httpf("altPairs_save failed pairs=%lu\n",(unsigned long)v.size());
}
void rememberAlternate(const string&a,const string&b){
 if(!suni::CompatiblePair(a,b))return;
 if(unifiedAlternates[a]==b&&unifiedAlternates[b]==a)return;
 unifiedAlternates[a]=b;unifiedAlternates[b]=a;
 persistAlternates();
 // A newly discovered provider changes the canonical work key: rewrite every
 // stored progress record so older keys stay reachable.
 reconcileProgressKeys();
}
bool isReliablePair(const string&a,const string&b){
 if(!suni::CompatiblePair(a,b))return false;
 auto it=unifiedAlternates.find(a);
 if(it!=unifiedAlternates.end()&&it->second==b)return true;
 auto jt=unifiedAlternates.find(b);
 if(jt!=unifiedAlternates.end()&&jt->second==a)return true;
 return grp::ReliableAlternate(a,b);
}
string reliableAlternateFor(const string&u){
 if(!starts(u,"https://")||!series(u,base(u)))return "";
 auto ait=unifiedAlternates.find(u);
 if(ait!=unifiedAlternates.end()&&suni::CompatiblePair(u,ait->second))return ait->second;
#ifndef M3_NO_LIBRARY_ALTERNATES
 // Verified associations persisted in libraryV2 survive a restart even when
 // altPairs is missing, so the provider selector stays available. The macro
 // lets host probes extract this function without the SD adapter.
 {const string reg=registeredAlternateFor(u);if(!reg.empty())return reg;}
#endif
 for(const auto&x:results)if(isReliablePair(u,x))return x;
 for(auto &x:load("history"))if(isReliablePair(u,x))return x;
 for(auto &x:load("saved"))if(isReliablePair(u,x))return x;
 for(const auto&x:feed)if(isReliablePair(u,x))return x;
 for(const auto&x:feedK)if(isReliablePair(u,x))return x;
 for(const auto&x:feedR)if(isReliablePair(u,x))return x;
 for(const auto&x:feedM)if(isReliablePair(u,x))return x;
 return "";
}
List groupReliable(const List&raw,map<string,string>&alts){
 // Parse immutable URL facts once per row rebuild. Pair associations remain
 // live because rememberAlternate may change them between iterations.
 struct Fact { bool valid=false;char provider=0;Lang lang=Lang::Es;string key; };
 vector<Fact> facts;facts.reserve(raw.size());
 for(const auto&u:raw){
  Fact f;f.valid=series(u,base(u));
  if(f.valid){f.provider=providerOf(u);f.lang=locale::ProviderLang(f.provider);f.key=grp::SeriesKey(u);}
  facts.push_back(std::move(f));
 }
 // `alts` is a view-level map. Previous entries are kept additively: clearing
 // them dropped pairs that were still valid for the provider selector.
 List out;set<string>used;
 for(size_t i=0;i<raw.size();++i){
  const string&u=raw[i];const Fact& a=facts[i];
  if(used.count(u))continue;
  out.push_back(u);used.insert(u);
  if(!a.valid||!starts(u,"https://"))continue;
  string alt;
  auto it=unifiedAlternates.find(u);
  // Original forward scan retained the last match; reverse scan can stop
  // immediately at that same candidate. Neither scan mutates the map.
  for(size_t j=raw.size();j>0;){
   --j;const Fact& b=facts[j];const string&v=raw[j];
   if(!b.valid||a.provider==b.provider||a.lang!=b.lang||used.count(v))continue;
   if((!a.key.empty()&&a.key==b.key)||(it!=unifiedAlternates.end()&&it->second==v)){
    alt=v;break;
   }
   auto jt=unifiedAlternates.find(v);
   if(jt!=unifiedAlternates.end()&&jt->second==u){alt=v;break;}
  }
  if(!alt.empty()){used.insert(alt);alts[u]=alt;alts[alt]=u;rememberAlternate(u,alt);}
 }
 return out;
}
List mergeFeeds(const List&a,const List&b,map<string,string>&alts){
 vector<grp::Candidate> cands;
 for(const auto&u:a){grp::Candidate c;c.provider=providerOf(u);c.url=u;c.title=titleOf(u);cands.push_back(c);}
 for(const auto&u:b){grp::Candidate c;c.provider=providerOf(u);c.url=u;c.title=titleOf(u);cands.push_back(c);}
 auto out=grp::GroupCandidates(cands,contentLanguage);
 List result;
 for(const auto&g:out.groups){
  if(g.members.empty())continue;
  result.push_back(g.members[0].url);
  if(g.members.size()>1){
   alts[g.members[0].url]=g.members[1].url;alts[g.members[1].url]=g.members[0].url;
   rememberAlternate(g.members[0].url,g.members[1].url);
   if(!images.count(g.members[0].url)&&images.count(g.members[1].url))
    images[g.members[0].url]=images[g.members[1].url];
  }
 }
 return result;
}
char contentPreferred(){
 return locale::ParsePref(load(locale::PrefKey(contentLanguage)),contentLanguage);
}
List searchForContent(Network &net,const string&q){
 const List bases=contentBases();
 const string label=tr(contentLanguage==Lang::En?"Automático inglés":contentLanguage==Lang::Ru?"Automático ruso":"Automático español");
 List out=net.searchMany(q,bases,label);
 for(const auto &kv:remangaSearchCovers)images[kv.first]=kv.second;
 remangaSearchCovers.clear();
 for(const auto &kv:mangalibSearchCovers)images[kv.first]=kv.second;
 mangalibSearchCovers.clear();
 return out;
}
template<class Client>
List fetchSeries(Client&net,string &u,string &html,const string &alternate){
 const u64 start=osGetTime(),deadline=start+12000;
 for(int i=0;i<2;++i){
  if(cancel||stop)break;
  if(i)switching23(base(u));
  string candidate=i?alternate:u;
  if(i&&candidate.empty())candidate=discover22(net,u,deadline);
  // Automatic recovery must stay inside the active content language.
  if(i&&!candidate.empty()&&!locale::ProviderAllowed(contentLanguage,providerOf(candidate)))candidate.clear();
  if(candidate.empty()||cancel||stop)break;
  const u64 end=i?deadline:start+budget23(base(u),start);
  if(!net.get(candidate,html,"",nullptr,9L,end)){
   if(!cancel&&!stop)health23(base(candidate),false,osGetTime(),result23(net),status23(net));
   continue;
  }
  auto chapters=fetchChapters(net,candidate,html,end,9L);
  if(!chapters.empty()){health23(base(candidate),true,osGetTime());u=candidate;return chapters;}
  if(err.empty())err=result23(net)!=CURLE_OK||status23(net)>=400?"No se pudieron cargar los capitulos.":"Sin capitulos disponibles.";
 }
 return {};
}
template<class Client>
bool switchSessionProvider(Client &net){
 const string from=session.parent;
 if(from.empty())return false;
 const string alt=reliableAlternateFor(from);
 if(alt.empty()||providerOf(alt)==providerOf(from)||
    !locale::ProviderAllowed(contentLanguage,providerOf(alt)))return false;
 display("Capitulos",{},0,"B  Cancelar",nameOf(alt));
 string u=alt,html;
 // Keep the previous session/chapters intact if the new provider fails.
 auto chapters=fetchSeries(net,u,html,"");
 if(chapters.empty()){notice(err);return false;}
 rememberAlternate(from,u);
 save("workPref"+sourceKey20(from),{u});
 save("workPref"+sourceKey20(u),{u});
 if(images.count(from)&&!images.count(u))images[u]=images[from];
 if(images.count(u)&&!images.count(from))images[from]=images[u];
 // Preserve logical chapter progress across providers. The newest shared
 // record (work + chapter equivalence) wins over older per-provider marks;
 // original resume/progress files are never erased.
 int pos=logicalChapterIndex(u,chapters,"switch");
 if(pos<0){
  auto oldMark=load("resume"+idof(from));
  if(oldMark.size()>=3&&oldMark[0]==from){
   vector<chap::Key> known;
   for(const auto &ch:chapters)known.push_back(chap::Parse(ch));
   pos=chap::FindEquivalent(known,chap::Parse(oldMark[2]));
  }
 }
 if(pos<0){
  auto newMark=load("resume"+idof(u));
  if(newMark.size()>=3&&newMark[0]==u)pos=match12(u,chapters,newMark);
 }
 session.parent=u;session.chapters=move(chapters);session.pos=max(0,pos);
 session.single=false;session.direct=false;session.returnHome=false;
 audit19::httpf("source_switch from=%c to=%c work=%08x auto=0 pos=%d\n",
   providerOf(from),providerOf(u),audit19::urlId(sourceKey20(from)),session.pos);
 return true;
}
// Only group unambiguous exact slugs across providers in the view.
// The original URLs, local files and per-provider bookmarks stay independent.
string seriesKey(const string&u){
 if(!series(u,base(u)))return "";
 char p=providerOf(u);
 string slug=p=='I'?seriesIdSlug(u):last(withoutSlash(u));
 if(p=='R'&&!slug.empty()&&slug[0]=='<'){
  size_t end=slug.find('>');
  if(end!=string::npos&&end+1<slug.size())slug=slug.substr(end+1);
 }
 if(p=='K'&&slug.rfind('.')!=string::npos)slug.resize(slug.rfind('.'));
 for(char &c:slug)c=tolower((unsigned char)c);
 return slug;
}
string sourceKey20(const string&u){string k=seriesKey(u);return k.empty()?"":identity22(k);}
List groupedHistory(const List&raw,map<string,string>&alternates){
 List out;set<string>used;alternates.clear();
 // Like the saved shelf, history only needs immutable URL facts once per
 // rebuild. Keep both explicit alternate directions live, including if
 // the caller's output map aliases the association map.
 struct Fact { bool valid=false;char provider=0;Lang lang=Lang::Es;string key; };
 vector<Fact> facts;facts.reserve(raw.size());
 char firstProvider[6]={};bool seenProvider[6]={},multipleProviders[6]={};
 for(const auto&u:raw){
  Fact f;f.valid=series(u,base(u));
  if(f.valid){f.provider=providerOf(u);f.lang=locale::ProviderLang(f.provider);f.key=grp::SeriesKey(u);
   const unsigned lang=(unsigned)f.lang;if(lang<6){if(!seenProvider[lang]){seenProvider[lang]=true;firstProvider[lang]=f.provider;}else if(firstProvider[lang]!=f.provider)multipleProviders[lang]=true;}}
  facts.push_back(std::move(f));
 }
 for(size_t i=0;i<raw.size();++i){
  const string&u=raw[i];const Fact&a=facts[i];
  if(used.count(u))continue;
  used.insert(u);
  string alt;
  if(a.valid&&((unsigned)a.lang>=6||multipleProviders[(unsigned)a.lang])){
   const auto it=unifiedAlternates.find(u);
   // Original forward scan retained the last match. Reverse order makes
   // the same choice without parsing every pair or scanning earlier hits.
   for(size_t j=raw.size();j>0;){
    --j;const Fact&b=facts[j];const string&v=raw[j];
    if(!b.valid||a.provider==b.provider||a.lang!=b.lang||used.count(v))continue;
    if((!a.key.empty()&&a.key==b.key)||(it!=unifiedAlternates.end()&&it->second==v)){alt=v;break;}
    auto jt=unifiedAlternates.find(v);
    if(jt!=unifiedAlternates.end()&&jt->second==u){alt=v;break;}
   }
  }
  out.push_back(u);
  if(!alt.empty()){used.insert(alt);alternates[u]=alt;alternates[alt]=u;}
 }
 return out;
}
bool validDirect(const string&u,const List&mark){
 if(mark.size()!=3||mark[0]!=u||!series(u,base(u))||mark[2].find_first_of("'\"")!=string::npos||mark[2].find("..")!=string::npos)return false;
 auto v=links("<a href='"+mark[2]+"'>",base(u),u);
 return v.size()==1&&v.front()==mark[2]&&filename(u,mark[2])==mark[1];
}
int match12(const string &u,const List&chapters,const List&mark){
 if(mark.size()<2||mark[0]!=u)return -1;
 // Every exact filename ends in the same case-sensitive provider/hash
 // suffix (15 bytes). Use it as a cheap rejection filter; hash collisions
 // still require full filename equality, and the first exact match wins.
 const string &file=mark[1];
 if(file.size()>=15){
  const size_t at=file.size()-15;
  if(file[at]==' '&&file[at+1]==providerLog(providerOf(u))&&file[at+2]=='-'&&file.compare(at+11,4,".cbz")==0){
   unsigned wanted=0;bool valid=true;
   for(size_t k=at+3;k<at+11;++k){
    const char c=file[k];
    if(c>='0'&&c<='9')wanted=(wanted<<4)|(unsigned)(c-'0');
    else if(c>='a'&&c<='f')wanted=(wanted<<4)|(unsigned)(c-'a'+10);
    else {valid=false;break;}
   }
   if(valid)for(size_t i=0;i<chapters.size();++i)
    if(filenameHash(chapters[i])==wanted&&filename(u,chapters[i])==file)return i;
  }
 }
 auto start=mark[1].rfind(" - "),end=mark[1].rfind(' ');
 if(start==string::npos||end<=start+3||end==string::npos)return -1;
 string number=mark[1].substr(start+3,end-start-3);
 if(number.find_first_not_of("0123456789.")!=string::npos)return -1;
 int index=-1;
 for(size_t i=0;i<chapters.size();++i)if(num(chapters[i])==number){if(index>=0)return -1;index=i;}
 return index;
}
int resumeIndex(const string &u,const List &chapters,const List &mark){return max(0,match12(u,chapters,mark));}
List history12(map<string,string>&alternates,map<string,string>&locals){
 List view;set<string>seen;locals.clear();
 for(auto &entry:load("history")){
  const auto item=sddelete::ProjectHistory(entry,[](const string &f){return exists(f);},
   [](const string &f){return owner(f);},[](const string &u){return series(u,base(u));});
  // Keep the original reading order even after deleting a linked download.
  // Missing offline-only CBZs are invisible until restored, never fake URLs.
  if(item.key.empty())continue;
  if(seen.insert(item.key).second){view.push_back(item.key);if(!item.local.empty())locals[item.key]=item.local;}
 }
 localLabels=locals;progressLabels.clear();return groupedHistory(view,alternates);
}
int cursor[5]={},shelf=0;
// Reader-to-grid navigation: open Resume exactly as before (single chapter,
// no index/network round-trip). On returning, restore only an exact chapter
// identity from the previous in-memory grid, a validated disk index, or the
// same provider's bounded fresh index. Never reset a bookmark or switch source.
static void restoreResumeGrid(const string& returnFile){
 if(!manga_reader::options().returning)return;
 // For legacy locally downloaded chapters without a bound index, recover
 // the exact provider/chapter from the stored reference. A standalone CBZ
 // or ambiguous association must not inherit another series' grid.
 if(!legacyParent15.empty()){
  const string parent=legacyParent15;
  const auto ref=load("ref"+idof(returnFile));
  session.chapters.clear();session.direct=session.single=session.returnHome=false;
  if(ref.size()!=2||ref[0]!=parent||!validDirect(parent,{parent,returnFile,ref[1]}))return;
  session.parent=parent;session.chapters={ref[1]};session.pos=0;session.single=true;legacyParent15.clear();
 }
 if(session.direct||session.chapters.empty()||
    session.pos<0||session.pos>=(int)session.chapters.size())return;
 if(!session.single){session.returnHome=false;return;}
 const string parent=session.parent,here=session.chapters[session.pos];
 if(!series(parent,base(parent)))return;
 auto restore=[&](List &items){
   auto it=find(items.begin(),items.end(),here);
   if(it==items.end())return false;
   session.pos=int(it-items.begin());
   session.chapters=move(items);session.single=false;session.returnHome=false;
   return true;
 };
 if(session.recentFullParent==parent&&restore(session.recentFullIndex)){
  session.recentFullParent.clear();return;
 }
 const auto disk=load("index15"+idof(parent));
 if(disk.size()>1&&disk.front()==parent){
  List validated;validated.reserve(disk.size()-1);
  bool ok=true;
  for(size_t i=1;i<disk.size();++i){
   const auto& url=disk[i];
   if(url.find_first_of("'\\\"")!=string::npos||url.find("..")!=string::npos){ok=false;break;}
   const auto parsed=links("<a href='"+url+"'>",base(parent),parent);
   if(parsed.size()!=1||parsed.front()!=url){ok=false;break;}
   validated.push_back(url);
  }
  if(ok&&restore(validated))return;
 }
 // No cached list: show cancelable progress first, flush the already
 // deferred return bookmark, then use a bounded same-provider lookup.
 display("Buscando capitulos",{},0,"B  Cancelar",titleOf(parent));
 manga_reader::options().finishReturn();
 Network net;string html;cancel=false;
 const u64 deadline=osGetTime()+6000;
 if(net.get(parent,html,"",nullptr,6L,deadline)&&!cancel&&!stop){
  auto fresh=fetchChapters(net,parent,html,deadline,6L);
  if(!cancel&&!stop&&!fresh.empty())restore(fresh);
 }
 cancel=false; // an optional catalog failure returns safely to the old menu
}
string menu(const string&returnFile){
 const bool wasReturning=manga_reader::options().returning!=0;
 initLocale();
 if(stop||!localeReady)return ""; // defer/exit setup safely, never browse using unconfirmed defaults
 loadSavedAlternates();
 restoreResumeGrid(returnFile);
 // Return directly to the chapter grid before scanning the library.
 if(!session.chapters.empty() && !session.direct){
   Network chaptersNet;
   string selected=session.run(chaptersNet);
   if(session.switchProvider){session.switchProvider=false;switchSessionProvider(chaptersNet);}
   if(stop||!selected.empty()){trimArt(8);return selected;}
 }
 Network net;Covers12 loader;
 UnifiedMenuSearch usr;
 int usPrevTab=0,usPrevSel=0;List usPrevResults;bool usPrevValid=false;
 if(feed.empty())for(auto &u:load("feedP"))if(series(u,P))feed.push_back(u);
 if(feedK.empty())for(auto &u:load("feedK"))if(series(u,K))feedK.push_back(u);
 if(feedR.empty())for(auto &u:load("feedR"))if(series(u,RSITE))feedR.push_back(u);
 if(feedM.empty())for(auto &u:load("feedM"))if(series(u,MSITE))feedM.push_back(u);
 if(!wasReturning)remove(path("download.part").c_str());
 hidSetRepeatParameters(20,5);
 bool dirty=true,rowsDirty=true,settingsDirty=true;set<string> repaired;
 map<string,string> alternates,locals;
   List hist=history12(alternates,locals),saved=load("saved"),files=local();
 vector<List> rows;List heads;
 using Setting=manga_settings_menu::Setting;
 manga_settings_menu::State settingsMenu;
 List settings;vector<Setting> actions;
 int motionTab=-1,motionSelection=-1,motionShelf=-1;
 for(auto &kv:alternates)unifiedAlternates[kv.first]=kv.second;
 while(!stop&&aptMainLoop()){
  cancel=false;
  if(!session.chapters.empty()){
   loader.clear();string s=session.run(net);
   if(session.switchProvider){session.switchProvider=false;switchSessionProvider(net);saved=load("saved");files=local();hist=history12(alternates,locals);rowsDirty=true;settingsDirty=true;dirty=true;continue;}
   if(!s.empty()||stop){trimArt(8);return s;}
   saved=load("saved");files=local();hist=history12(alternates,locals);
   for(auto &kv:alternates)unifiedAlternates[kv.first]=kv.second;
   rowsDirty=true;settingsDirty=true;dirty=true;
  }

  const bool contentEn=contentLanguage==Lang::En;
  const bool contentRu=contentLanguage==Lang::Ru;
  if(rowsDirty){
   rows.clear();heads.clear();
   map<string,string> savedAlts;
   List savedView=groupReliable(saved,savedAlts);
   for(auto &kv:savedAlts)unifiedAlternates[kv.first]=kv.second;
   if(!hist.empty()){rows.push_back(hist);heads.push_back("Seguir leyendo");}
   if(!savedView.empty()){rows.push_back(savedView);heads.push_back("Guardados");}
   List feedRow;map<string,string> feedAlts;
   if(contentEn)feedRow=mergeFeeds(feed,feedK,feedAlts);
   else if(contentRu)feedRow=mergeFeeds(feedR,feedM,feedAlts);
   if(!feedRow.empty()){
    for(auto &kv:feedAlts)unifiedAlternates[kv.first]=kv.second;
    rows.push_back(feedRow);heads.push_back("Novedades");
   }else{
    if(!feed.empty()&&contentEn){rows.push_back(feed);heads.push_back("Novedades / MangaPill");}
    if(!feedK.empty()&&contentEn){rows.push_back(feedK);heads.push_back("Novedades / MangaKatana");}
    if(!feedR.empty()&&contentRu){rows.push_back(feedR);heads.push_back("Novedades / ReManga");}
    if(!feedM.empty()&&contentRu){rows.push_back(feedM);heads.push_back("Novedades / MangaLib");}
   }
   if(feedRow.empty()){rows.push_back({"Buscar manga"});heads.push_back("Explorar");}
   rowsDirty=false;
  }
  shelf=min(shelf,(int)rows.size()-1);
  auto &opt=manga_reader::options();
  // Every entry to Settings from another tab begins at the category list.
  if(tab!=4&&settingsMenu.Back(cursor[4]))settingsDirty=true;
  if(settingsDirty){
   settings.clear();actions.clear();
   const reading_mode_utils::Mode readingMode=reading_mode_utils::Current(
       orientation_utils::IsLandscape(opt.orientation),opt.book_view,opt.dual_screen);
   const char *readingLabel=readingMode==reading_mode_utils::MODE_HORIZONTAL?"Horizontal":
       readingMode==reading_mode_utils::MODE_BOOK_VIEW?"Modo libro":
       readingMode==reading_mode_utils::MODE_DUAL_SCREEN?"Doble pantalla":"Normal";
   auto add=[&](Setting action,string label){
    if(manga_settings_menu::GroupOf(action)==settingsMenu.page){actions.push_back(action);settings.push_back(label);}
   };
   add(Setting::ReadingGroup,"Lectura");
   add(Setting::InterfaceGroup,"Interfaz");
   add(Setting::ContentGroup,"Contenido");
   add(Setting::SystemGroup,"Sistema");
   add(Setting::Rotation,tr("Lectura / ")+tr(readingLabel));
   add(Setting::Controls,tr("Controles personalizados"));
   string quality=opt.profile==0?tr("Auto "):opt.profile==1?tr("Eco "):"";
   quality+=opt.wide?"HD 800":opt.floorIndex(false)>2?"SS 400":"400";
   add(Setting::Quality,tr("Calidad / ")+quality);
   add(Setting::Sharp,tr("Nitidez / ")+
       (opt.strength()==0?"OFF":opt.strength()==1?tr("Suave"):tr("Alta")));
   if(opt.known())add(Setting::Engine,tr("En linea / ")+
     (opt.gpuFault?tr("CPU (fallback)"):opt.gpuAuto && opt.profile!=1?tr("GPU Auto"):"CPU"));
   add(Setting::Motion,tr("Animaciones")+ " / "+tr(nvMotionMode==0?"Automatica":nvMotionMode==1?"Completas":nvMotionMode==2?"Reducidas":"Desactivadas"));
   add(Setting::Theme,tr("Tema")+" / "+tr(nocturne_theme::Label(nocturne_theme::Current())));
   add(Setting::Model,string(opt.name())+(opt.last_output?tr(" / Ultima ")+to_string(opt.last_output):""));
   {
    const List bases=locale::ProvidersFor(contentLanguage);
    const char pref=contentPreferred();
    string sourceName=bases.size()>1?tr("Automatica")+" ("+providerLabel(bases[0])+" + "+providerLabel(bases[1])+")":(bases.empty()?"":providerLabel(bases[0]));
    if(pref!='A'&&pref!=0)for(const auto &b:bases)if(providerOf(b)==pref)sourceName=providerLabel(b);
    add(Setting::Provider,"Fuente   /   "+sourceName);
   }
   add(Setting::ContentLanguage,"Idioma de lectura");
   add(Setting::Language,"Idioma de interfaz");
   add(Setting::Diagnostics,"Comprobar fuentes");
   add(Setting::Logs,string("Logs de prueba   /   ")+(audit19::logging23()?"ON":"OFF"));
   add(Setting::Tutorial,"Repetir tutorial");
   add(Setting::Licenses,"Licencias de terceros");
   add(Setting::Update,"Buscar actualizaciones");
   add(Setting::Exit,"Salir de Manga3DS");
   settingsDirty=false;
  }
  List&v=tab==0?rows[shelf]:tab==1?results:tab==2?hist:tab==3?files:settings;
  int &p=cursor[tab];p=max(0,min(p,(int)v.size()-1));
  int first=tab==4?max(0,p-4):tab==0?max(0,p-3):p/4*4;
  bool refresh=false;
  int warm=first+4;u64 idleSince=osGetTime();
  // All navigation/library mutations leave this inner loop. Search may
  // update providers in place; clear before synchronizing its results.
  PaintAlternateMemo paintAlt;
  while(!stop&&aptMainLoop()){
   persistPollMain();
   if(usr.active){
    usr.anchorId=(tab==1&&!results.empty()&&p>=0&&p<(int)results.size())?usr.anchorAt(p):"";
    bool fin=false;
    bool ch=usr.poll(net,fin);
    if(ch||fin){
     paintAlt.Clear();
     map<string,string> viewAlts;int sel=cursor[1];
     bool sy=suni::SyncGridView(usr.state,results,viewAlts,images,coverFallback,sel,usr.anchorId);
     for(const auto&e:usr.state.Entries())for(const auto&it:e.items)nvStoreMeta(it.url,it.title,it.author);
     cursor[1]=sel;
     for(const auto&kv:viewAlts)if(kv.first<kv.second){
      unifiedAlternates[kv.first]=kv.second;unifiedAlternates[kv.second]=kv.first;
     }
     if(sy||ch)dirty=true;
     if(fin){
      persistAlternates();
      usr.finishLog();
      if(results.empty()&&!usr.timedOut&&!stop)notice(tr("Sin resultados"));
     }
    }
   }
   bool historyTab=tab==2||(tab==0&&shelf==0&&!hist.empty());
   auto &pred=prediction17;
   pred.select(historyTab&&!v.empty()&&!locals.count(v[p])&&series(v[p],base(v[p]))?v[p]:"");
   if(tab!=motionTab){nvStart(V4Fx::Tab);motionTab=tab;motionSelection=p;motionShelf=shelf;}
   else if(p!=motionSelection||shelf!=motionShelf){nvStart(V4Fx::Focus);motionSelection=p;motionShelf=shelf;}
   if(strip.update()||nvFrame()||nvBackgroundFrame()||(tab==4&&nvMascotTick()))dirty=true;
   // Refresh the digital loading indicator only when a search is pending.
   static uint32_t loadingPaint=0;
   if(usr.active&&tab==1&&v.empty()&&nvNow()-loadingPaint>=100){dirty=true;loadingPaint=nvNow();}
   if(dirty){
    const uint32_t nvPaintStart=nvNow();nvBeginVisible();
    string item=v.empty()?"":v[p];
    string desc=tab==4?item:tab==0?heads[shelf]:tab==1?"Resultados":tab==2?"Historial":"Descargas";
    if(item.empty())desc=tab==1?"X  Buscar manga":"Sin capitulos";
    string hint=tab==4?(settingsMenu.IsRoot()?"A Abrir   B Inicio   START Salir":"A Cambiar   B Volver"):tab==3?"Y Eliminar   A Abrir   L/R Pestanas":historyTab?"A Continuar   Y Capitulos   B Atras":"L/R Pestanas   X Buscar   A Abrir   B Atras";
    string action=tab==4?(settingsMenu.IsRoot()?"A Abrir":"A Cambiar"):historyTab?"A Continuar":item.empty()?"X Buscar manga":"A Abrir";
    info(tab==4?nvLastHero:item=="Buscar manga"?"":item,desc,hint,action,"",-1,&paintAlt);
    Canvas b(GFX_BOTTOM);
    nvDrawMain(b,v,p,first,heads,shelf,usr.active,query,tr(hint),tab==4&&!settingsMenu.IsRoot()?manga_settings_menu::Label(settingsMenu.page):nullptr);
    nvFinishVisible();nvRecordUiPaint(tab,nvPaintStart);present();loader.painted();dirty=false;
   }
   gspWaitForVBlank();hidScanInput();u32 k=hidKeysDown(),r=k|hidKeysDownRepeat();
   if(tab==3&&!v.empty()&&(k&KEY_TOUCH)){touchPosition t;hidTouchRead(&t);if(V4Layout::deleteAt(t.px,t.py))k|=KEY_Y;}
   if(nvExitPressed(k)){
    if(nvConfirmExit()){
     if(usr.active){usr.cancel();usr.finishLog();}
     return "";
    }
    dirty=true;continue;
   }
   if(k&KEY_B){
    if(tab==4&&settingsMenu.Back(p)){settingsDirty=true;dirty=true;nvStart(V4Fx::Back);break;}
    if(usr.active&&tab==1){
     usr.cancel();usr.finishLog();persistAlternates();
     if(usPrevValid){results=usPrevResults;cursor[1]=usPrevSel;tab=usPrevTab;}
     dirty=true;break;
    }
    if(tab==0){if(nvConfirmExit())return "";dirty=true;continue;}tab=0;motionTab=tab;motionSelection=cursor[0];motionShelf=shelf;nvStart(V4Fx::Back);dirty=true;break;
   }
   if(k&(KEY_L|KEY_R)){tab=(tab+((k&KEY_R)?1:4))%5;dirty=true;break;}
   if(tab==3&&(k&KEY_Y)&&!v.empty()){
    loader.clear();const string selected=v[p],parent=owner(selected);int choice=0;
    List actions={"Cancelar","Eliminar capitulo"};
    if(series(parent,base(parent)))actions.push_back("Eliminar serie");
    const int action=pick("Eliminar descarga",actions,choice,"A Seleccionar / B Volver",titleOf(parent));
    if(action>0){
     const List targets=sddelete::Plan(files,selected,action==2,[](const string &f){return owner(f);},
      [](const string &u){return series(u,base(u));});
     const auto readSize=[](const string &file,uint64_t &size){
      struct stat st{};
      if(stat((paths::GetBookDir()+"/"+file).c_str(),&st)!=0||!S_ISREG(st.st_mode)||st.st_size<0)return false;
      size=(uint64_t)st.st_size;return true;
     };
     const auto sizeLabel=[](const sddelete::SizeEstimate &estimate){
      if(!estimate.complete)return tr("Tamano no disponible");
      char buf[64];if(estimate.bytes<1024ull*1024)
       snprintf(buf,sizeof(buf),"%.1f KiB",(double)estimate.bytes/1024.0);
      else snprintf(buf,sizeof(buf),"%.1f MiB",(double)estimate.bytes/(1024.0*1024.0));
      return string(buf);
     };
     const auto estimate=sddelete::Measure(targets,readSize);
     // Keep the size first: a long title must not hide the amount or count.
     const string target=sizeLabel(estimate)+" / "+to_string(targets.size())+" "+tr("Capitulos")+" / "+(action==2?titleOf(parent):titleOf(selected));
     int confirm=0;
     if(!targets.empty()&&pick("Confirmar",{"Cancelar","Eliminar"},confirm,"A Seleccionar / B Volver",target)==1){
      // Do not touch history, ref*, page*, resume*, progressV2 or favorites.
      // Unlink only validated CBZ basenames; directories cannot be removed.
      const auto measured=sddelete::ExecuteMeasured(targets,readSize,[](const string &file){return unlink((paths::GetBookDir()+"/"+file).c_str())==0;});
      const auto &outcome=measured.result;
      audit19::readerLog("r12_sd_delete",-1,"planned=%u removed=%u failed=%u bytes=%llu size_known=%d",
        (unsigned)targets.size(),(unsigned)outcome.removed.size(),outcome.failed,
        (unsigned long long)measured.size.bytes,measured.size.complete?1:0);
      haveFiles05=false;
      if(libraryReady&&sddelete::DetachRemoved(libraryUnified,outcome.removed)){
       if(!saveUnifiedLibrary())notice("Error de escritura. Comprueba la SD.");
      }
      hist=history12(alternates,locals);files=local();rowsDirty=true;
      if(!outcome.removed.empty()){
       nvStart(V4Fx::Complete);
       notice(tr("Archivos eliminados: ")+to_string(outcome.removed.size())+" / "+tr("Tamano eliminado: ")+sizeLabel(measured.size));
      }
      if(outcome.failed)notice("Algunos archivos no se pudieron eliminar.");
     }
    }dirty=true;break;
   }
   bool grid=historyTab&&(k&KEY_Y);bool open=grid||(k&KEY_A),search=k&KEY_X;
   if(open&&usr.active&&tab==1&&!grid){
    if(results.empty())open=false;
    else{usr.finishNow();persistAlternates();usr.finishLog();usr.anchorId.clear();}
   }
   int dx=!!(r&KEY_RIGHT)-!!(r&KEY_LEFT),dy=!!(r&KEY_DOWN)-!!(r&KEY_UP);
   if(tab==0&&dy){int ns=max(0,min((int)rows.size()-1,shelf+dy));if(ns!=shelf){shelf=ns;p=0;dirty=true;}break;}
   if(dx||dy){int np=max(0,min((int)v.size()-1,p+dx+dy*(tab==1?4:1)));if(np!=p){p=np;dirty=true;}break;}
   if(k&KEY_TOUCH){
    touchPosition t;hidTouchRead(&t);int x=t.px,y=t.py,n=-1;
    int nt=V4Layout::navAt(x,y);
    if(nt>=0){
     if(nt==4&&tab==4&&settingsMenu.Back(p)){settingsDirty=true;dirty=true;nvStart(V4Fx::Back);}
     else if(nt!=tab){tab=nt;dirty=true;}
     break;
    }
    if(tab==0){
     int f=nvFilterHit(heads,x,y);
     if(f>=0){if(f!=shelf){shelf=f;p=0;dirty=true;}break;}
     if(!v.empty()&&v[p]=="Buscar manga"){
      if(y>=70&&y<180)search=true;
     }else{int i=V4Layout::gridAt(x,y);if(i>=0)n=first+i;}
    }else if(tab==1){
     if(y>=42&&y<66)search=true;
     else{int i=V4Layout::gridAt(x,y);if(i>=0)n=first+i;}
    }else if(tab==4){
     if(!settingsMenu.IsRoot()&&manga_settings_menu::BackHit(x,y)&&settingsMenu.Back(p)){settingsDirty=true;dirty=true;nvStart(V4Fx::Back);break;}
     int i=V4Layout::listAt(y,true);
     if(i>=0&&i<5)n=first+i;
    }else{
     int i=V4Layout::gridAt(x,y);
     if(i>=0)n=first+i;
    }
    if(n>=0&&n<(int)v.size()){if(n==p)open=true;else{p=n;dirty=true;break;}}
   }
   if(search||(open&&((tab==1&&v.empty())||(tab==0&&v[p]=="Buscar manga")))){
    prediction17.reset();
    if(usr.active){
     usr.cancel();usr.finishLog();persistAlternates();
     if(usPrevValid){results=usPrevResults;cursor[1]=usPrevSel;tab=usPrevTab;}
    }
    loader.clear();string q=keyinput();dirty=true;if(q.empty())break;
    usPrevTab=tab;usPrevSel=cursor[1];usPrevResults=results;usPrevValid=true;
    // R08E2: keep cover cache entries; cancelling restores usPrevResults and
    // cover fallback needs those keys intact (no destructive cache erase).
    results.clear();cursor[1]=0;query=q;
    // Same single search interface: start both providers, stay in tab 1.
    if(!usr.begin(net,q)){notice(tr("Sin resultados"));break;}
    tab=1;dirty=true;break;
   }
   if(open&&!v.empty()){
    if(!grid&&tab!=4)audit19::begin(grid?"grid":tab==3?"local":historyTab?(locals.count(v[p])?"history_local":"history"):"menu");
    dirty=true;loader.clear();if(grid)gridCancel18();
    if(tab==4){
     const auto action=actions[p];
     if(settingsMenu.Enter(action,p)){settingsDirty=true;dirty=true;nvStart(V4Fx::Focus);break;}
     if(action==Setting::Rotation){
      const reading_mode_utils::Mode current=reading_mode_utils::Current(
          orientation_utils::IsLandscape(opt.orientation),opt.book_view,opt.dual_screen);
      const List readingOpts={tr("Normal"),tr("Horizontal"),tr("Modo libro"),tr("Doble pantalla")};
      int selected=(int)current;
      const int picked=pick(tr("Modo de lectura"),readingOpts,selected,"A  Elegir    B  Atras");
      if(picked>=0 && picked!=(int)current){
       if(App *app=App::GetInstance()){
        app->ApplyReadingMode((reading_mode_utils::Mode)picked);
        app->MarkBookLayoutDirty();
       }
       settingsDirty=true;
      }
      break;
     }
     if(action==Setting::Controls){
      if(App::GetInstance()){
       manga_reader::options().request_controls=true;
       return "";
      }
      break;
     }
     if(action==Setting::Motion){
       int choice=nvMotionMode;
       const int picked=pick("Animaciones",{tr("Automatica"),tr("Completas"),tr("Reducidas"),tr("Desactivadas")},choice,"A  Elegir    B  Atras");
       if(picked>=0&&picked<4&&picked!=nvMotionMode){
         if(save("nocturneMotion",{to_string(picked)})){
           nvMotionMode=picked;v4anim=V4Animation();nvBackdrop.reset();nvBgUntil=0;settingsDirty=true;dirty=true;
         }else notice("Error de escritura");
       }
       break;
     }
     if(action==Setting::Theme){
       List themes;for(int i=0;i<nocturne_theme::Count;++i)themes.push_back(tr(nocturne_theme::Label(i)));
       int choice=nocturne_theme::Current();
       const int picked=pick("Tema",themes,choice,"A  Elegir    B  Atras");
       if(nocturne_theme::Valid(picked)&&picked!=nocturne_theme::Current()){
         // Persist first, so a failed write cannot leave UI and SD disagreeing.
         if(save("nocturneTheme",{to_string(picked)})){
           nocturne_theme::Set(picked);v4anim=V4Animation();nvBackdrop.reset();nvBgUntil=0;settingsDirty=true;dirty=true;
         }else notice("Error de escritura");
       }
       break;
     }
     if(action==Setting::Model){notice("SS: supermuestreo. HD: 800 x 240.");break;}
     if(action==Setting::Engine){
       if(opt.profile==1){notice("Eco usa CPU");break;}
       const bool enable=opt.gpuFault || !opt.gpuAuto;
       if(save(opt.modern()?"streamGPU04":"streamGPU05Old",{enable?"1":"0"})){opt.gpuAuto=enable;opt.gpuFault=false;settingsDirty=true;}
       else notice("Error de escritura");
       break;
     }
     if(action==Setting::Quality || action==Setting::Sharp){
       auto old=opt;
       if(action==Setting::Quality)opt.profile=(opt.profile+1)%(opt.capable?4:3);
       else if(opt.profile==1 || !opt.known()){notice("Usa Auto en una consola detectada");break;}
       else opt.sharp=(opt.sharp+1)%3;
       opt.resolve();
       if(!save("readerQuality02",{to_string(opt.profile),to_string(opt.sharp)})){opt=old;notice("Error de escritura");}
       else settingsDirty=true;
       break;
     }
     if(action==Setting::Tutorial){loader.clear();nvReplayTour(true);dirty=true;break;}
     if(action==Setting::Licenses){loader.clear();nvShowThirdPartyLicenses();dirty=true;break;}
     if(action==Setting::Update){prediction17.reset();loader.clear();nvUpdateManga3DS();dirty=true;break;}
     if(action==Setting::Exit){if(nvConfirmExit())return "";dirty=true;break;}
     if(action==Setting::Language){chooseLanguage(false);settingsDirty=true;rowsDirty=true;break;}
     if(action==Setting::ContentLanguage){
       List opts=onboarding::contentOptions();
       int pos=contentLanguage==Lang::En?1:contentLanguage==Lang::Ru?2:0;
       int selected=pick("Idioma de lectura",opts,pos,"A  Elegir    B  Atras");
       if(selected>=0){
        const Lang next=selected==2?Lang::Ru:selected==1?Lang::En:Lang::Es;
        if(next!=contentLanguage){
         if(save("contentLang",{locale::Code(next)})){
          contentLanguage=next;
          results.clear();query.clear();visible.clear();progressLabels.clear();localLabels.clear();
          prediction17.reset();prediction17.forget();adjacent15.clear();
          if(contentLanguage==Lang::En){
           if(feed.empty())for(auto &u:load("feedP"))if(series(u,P))feed.push_back(u);
           if(feedK.empty())for(auto &u:load("feedK"))if(series(u,K))feedK.push_back(u);
          }
          if(contentLanguage==Lang::Ru&&feedR.empty())
           for(auto &u:load("feedR"))if(series(u,RSITE))feedR.push_back(u);
          if(contentLanguage==Lang::Ru&&feedM.empty())
           for(auto &u:load("feedM"))if(series(u,MSITE))feedM.push_back(u);
          hist=history12(alternates,locals);saved=load("saved");
          rowsDirty=true;settingsDirty=true;
          shelf=0;cursor[1]=0;cursor[2]=0;
         }else notice("Error de escritura");
        }
       }
       break;
     }
     if(action==Setting::Provider){
       const List bases=locale::ProvidersFor(contentLanguage);
       List opts={tr("Automatica")};
       for(const auto &b:bases)opts.push_back(providerLabel(b));
       const char pref=contentPreferred();
       int cur=0;if(pref!='A'&&pref!=0){for(size_t i=0;i<bases.size();++i)if(providerOf(bases[i])==pref)cur=(int)i+1;}
       int selected=pick("Fuente",opts,cur,"A  Elegir    B  Atras");
       if(selected>=0){
        const char chosen=selected==0?'A':providerOf(bases[(size_t)min(selected-1,(int)bases.size()-1)]);
        if(!save(locale::PrefKey(contentLanguage),{chosen=='A'?string("auto"):string(1,chosen)}))
         notice("Error de escritura");
        else settingsDirty=true;
       }
       break;
     }
     if(action==Setting::Diagnostics){prediction17.reset();loader.clear();diagnostics23();break;}
     if(action==Setting::Logs){
       if(audit19::logging23()){audit19::sessionEnd();audit19::toggle23();}
       else{audit19::toggle23();manga_net::Reset();audit19::sessionInfo();audit19::flushAll();}
       settingsDirty=true;
       break;}
     break;
    }
    string u=v[p];
    if(historyTab&&!grid&&locals.count(u)&&exists(locals[u])){trimArt(8);return locals[u];}
    if(historyTab&&!grid){
     auto mark=load("resume"+idof(u));
     bool direct=validDirect(u,mark);
     prog::Record latest;
     if(direct&&latestSharedForWork(u,latest)&&latest.chapterUrl!=mark[2])direct=false;
     if(direct){
      session.parent=u;session.chapters={mark[2]};session.pos=0;
      session.single=session.direct=true;break;
     }
    }
    if(!starts(u,"https://")){if(exists(u)){trimArt(8);return u;}notice("Falta el archivo en la SD.");break;}
    // Opening a work from another content language needs an explicit change.
    if(locale::ProviderLang(providerOf(u))!=contentLanguage){
     int choice=0;
     const int picked=pick("Idioma del contenido distinto",
       {tr("Cambiar y abrir"),tr("Cancelar")},choice,"A  Elegir    B  Atras",
       tr("Disponible en ")+providerLabel(u));
     if(picked!=0)break;
     if(!save("contentLang",{locale::Code(locale::ProviderLang(providerOf(u)))})){notice("Error de escritura");break;}
     contentLanguage=locale::ProviderLang(providerOf(u));
     results.clear();query.clear();visible.clear();progressLabels.clear();localLabels.clear();
     prediction17.reset();prediction17.forget();adjacent15.clear();
     rowsDirty=true;settingsDirty=true;
     dirty=true;
    }
    string html;display("Capitulos",{},0,"B  Cancelar",nameOf(u));
    string alternate;
    if((tab==2 || (tab==0 && !hist.empty() && shelf==0)) && alternates.count(u))
      alternate=alternates.at(u);
    if(alternate.empty()||!isReliablePair(u,alternate))alternate=reliableAlternateFor(u);
    List prefList=load("workPref"+sourceKey20(u));
    if(!prefList.empty()&&isReliablePair(u,prefList.front())&&
       locale::ProviderAllowed(contentLanguage,providerOf(prefList.front()))){
     const string pref=prefList.front();
     if(pref!=u)alternate=u,u=pref;
     else if(alternate.empty())alternate=reliableAlternateFor(u);
    }
    if(alternate==u)alternate.clear();
    if(!alternate.empty()&&(!locale::ProviderAllowed(contentLanguage,providerOf(alternate))||
       !isReliablePair(u,alternate)))alternate.clear();
    auto chapters=fetchSeries(net,u,html,alternate);
    if(chapters.empty()){notice(err);break;}
    if(!alternate.empty()){
     rememberAlternate(u,alternate);
     if(!images.count(u)&&images.count(alternate))images[u]=images[alternate];
    }
    persistAlternates();
    if(providerOf(u)=='R'){
     RemangaTitleInfo info;
     if(remangaParseTitle(html,info)){
      if(!info.description.empty())synopsis[u]=info.description;
      if(!images.count(u)&&!info.cover.empty())images[u]=info.cover;
     }
    }else if(providerOf(u)=='M'){
     MangaLibTitleInfo info;
     if(mangaLibParseTitle(html,info)){
      if(!info.description.empty())synopsis[u]=info.description;
      if(!images.count(u)&&!info.cover.empty())images[u]=info.cover;
     }
    }else{
     synopsis[u]=meta(html,"og:description");if(synopsis[u].empty())synopsis[u]=meta(html,"description");
     string auth=meta(html,"book:author");if(auth.empty())auth=meta(html,"og:book:author");
     if(!auth.empty()&&!starts(auth,"http"))nvStoreMeta(u,"",auth);
     if(!images.count(u)){string img=extractCoverUrl(html,base(u));if(starts(img,"https://"))images[u]=img;}
    }
    cacheRead(u); // Never delay opening chapters for a cover.
    session.parent=u;session.chapters=move(chapters);
    int match=logicalChapterIndex(u,session.chapters,"open");
    const bool sharedChapter=match>=0;
    if(match<0)match=match12(u,session.chapters,load("resume"+idof(u)));
    session.pos=max(0,match);session.single=false;
    session.direct=historyTab&&!grid&&!sharedChapter&&match>=0;
    break;
   }
   if(tab==3){
    for(int q=first;q<min(first+3,(int)v.size());q++)if(repaired.insert(v[q]).second){if(recoverLocalCover(v[q])){dirty=true;refresh=true;}break;}
    if(refresh)break;
   }
   // On a settled results screen let one idle lane warm the following
   // row. No extra detail requests, and never displace a visible cover.
   bool extra=false;
   if(tab==1&&warm<min(first+8,(int)v.size())&&osGetTime()-idleSince>=350 &&
      !loader.a.h&&!loader.a.queued&&!loader.a.decoding &&
      !loader.b.h&&!loader.b.queued&&!loader.b.decoding &&
      !loader.c.h&&!loader.c.queued&&!loader.c.decoding &&
      all_of(visible.begin(),visible.end(),[](const string&u){return !artFor(u).empty();})){
    const string &key=v[warm++];
    if(images.count(key)){
     cacheRead(key);
     if(artFor(key).empty()){visible.push_back(key);extra=true;}
    }
   }
   if(!pred.key.empty()&&!pred.tried&&osGetTime()-pred.since>=220){
    pred.tried=true;
    auto mark=load("resume"+idof(pred.key));
    if(validDirect(pred.key,mark)&&!exists(mark[1])){
     pred.chapter=mark[2];
     auto progress=readProgress("Online - "+mark[1]);
     pred.page=progress.page;pred.total=progress.count;
     const bool haveSession=session.lastChapter==pred.chapter&&!session.lastPages.empty()&&osGetTime()-session.fetchedAt<90000;
     if(pred.recover(mark[2],progress.page,progress.count)){ /* exact image ready */ }
     else if(!haveSession){
      List disk;
      if(loadPageIndex05(pred.key,pred.chapter,disk,progress.page>=0?progress.count:0)){
       pred.seed(pred.chapter,disk,osGetTime());
       audit19::prediction("history_disk",pred.page,audit19::urlId(pred.chapter),"cached",-1,-1,0,0);
      }else{
      pred.job.start(pred.chapter);
      audit19::prediction("history_start",pred.page,audit19::urlId(pred.chapter),progress.page>=0?"saved_page":"no_saved_page",-1,-1,0,0,("pages="+to_string(progress.count)).c_str());
      }
     }else{
      pred.seed(pred.chapter,session.lastPages,session.fetchedAt);
      audit19::prediction("history_seed",pred.page,audit19::urlId(pred.chapter),"index_ram",-1,-1,0,0,("pages="+to_string(session.lastPages.size())).c_str());
     }
    }
   }
   if(pred.job.handle)pred.pump();
   bool changed=!pred.job.handle&&loader.tick(net,tab==0&&contentEn,tab==0&&contentEn,tab==0&&contentRu,tab==0&&contentRu);
   if(extra)visible.pop_back();
   if(changed){
    if(tab==0)rowsDirty=true;
    dirty=true;refresh=true;break;
   }
  }
  if(refresh)dirty=true;
 }
 return "";
}
