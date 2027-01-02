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
#line 380 "/workspace/scratch/4f278e40b3db/deepness-recovery/source/include/manga_home.inc"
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
