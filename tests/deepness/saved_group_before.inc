List groupReliable(const List&raw,map<string,string>&alts){
 AlternateBatch03 batch;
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
