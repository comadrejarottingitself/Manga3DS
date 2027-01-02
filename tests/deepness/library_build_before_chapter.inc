namespace m3 { namespace mig {
inline uid::Library BuildLibraryFromLegacyBeforeChapter(Lang uiFallback, const LegacyInputs &in,
                                           Report &report, const vector<string>* historyOverride=nullptr,
                                           const vector<string>* savedOverride=nullptr) {
  (void)uiFallback;
  const auto& history=historyOverride?*historyOverride:in.history;
  const auto& saved=savedOverride?*savedOverride:in.saved;
  uid::Library lib;
  struct ByText{bool operator()(const string*a,const string*b)const{return *a<*b;}};
  vector<const string*> urls;
  {
    set<const string*,ByText> unique;
    const auto addUnique=[&](const string&u){
      if(u.empty()||!starts(u,"https://")||!series(u,base(u)))return;
      if(unique.find(&u)==unique.end()){unique.insert(&u);urls.push_back(&u);}
    };
    for(const auto&u:history)addUnique(u);
    for(const auto&u:saved)addUnique(u);
    for(const auto&kv:in.downloads)addUnique(kv.second);
    for(const auto&u:in.refFiles)addUnique(u);
  }
  // Preserve the original URL order and exact conservative grouping. The
  // normalized key and provider facts are computed once; cluster ownership
  // borrows stable map keys, and ambiguous clusters never merge.
  struct Cluster{vector<size_t> rows;unsigned providers=0;bool ambiguous=false;};
  map<string,Cluster> clusters;
  struct Fact{const string*url=nullptr;const string*key=nullptr;Cluster*cluster=nullptr;char provider=0;Lang lang=Lang::Es;bool placed=false;};
  vector<Fact> facts;facts.reserve(urls.size());
  for(const auto*u:urls){
    Fact f;f.url=u;f.provider=providerOf(*u);f.lang=locale::ProviderLang(f.provider);
    string key=grp::SeriesKey(*u);
    if(!key.empty()){
      auto it=clusters.find(key);
      if(it==clusters.end())it=clusters.emplace(std::move(key),Cluster()).first;
      f.key=&it->first;f.cluster=&it->second;
      auto&c=it->second;c.rows.push_back(facts.size());
      if(f.provider>='A'&&f.provider<='Z'){
        const unsigned bit=1u<<(unsigned)(f.provider-'A');
        if(c.providers&bit)c.ambiguous=true;
        c.providers|=bit;
      }else c.ambiguous=true; // series() admits only known uppercase providers
    }
    facts.push_back(f);
  }
  vector<const string*>().swap(urls);
  for(auto&f:facts){
    if(f.placed)continue;
    uid::Work w;w.lang=f.lang;if(f.key)w.normKey=*f.key;
    w.canonicalTitle=uid::ProviderSlug(*f.url);
    uid::Ref r;r.provider=f.provider;r.url=*f.url;r.slug=w.canonicalTitle;uid::AddRef(w,r);f.placed=true;
    if(f.cluster&&!f.cluster->ambiguous){
      for(size_t i:f.cluster->rows){
        auto&o=facts[i];if(o.placed||o.url==f.url||o.provider==f.provider||o.lang!=f.lang)continue;
        // Exact nonempty normalized key is already proven by this cluster;
        // same language and different provider are ReliableAlternate's
        // remaining conditions. Original cluster order remains unchanged.
        uid::Ref ref;ref.provider=o.provider;ref.url=*o.url;ref.slug=uid::ProviderSlug(*o.url);
        uid::AddRef(w,ref);o.placed=true;
      }
    }
    w.id=uid::WorkIdForWork(w);lib.works[w.id]=std::move(w);
  }
  const size_t refCount=facts.size();
  vector<Fact>().swap(facts);clusters.clear();
  // Build once after all work construction (including any ID collision):
  // first map-order owner of a URL wins exactly as in the original scan.
  struct RefEntry{const string*url;const string*id;uid::Work*work;};
  vector<RefEntry> index;index.reserve(refCount);
  for(auto&kv:lib.works)for(const auto&r:kv.second.refs)index.push_back(RefEntry{&r.url,&kv.first,&kv.second});
  std::sort(index.begin(),index.end(),[](const RefEntry&a,const RefEntry&b){return *a.url!=*b.url?*a.url<*b.url:*a.id<*b.id;});
  const auto findWork=[&](const string&url)->uid::Work*{
    const auto it=std::lower_bound(index.begin(),index.end(),url,[](const RefEntry&r,const string&u){return *r.url<u;});
    return it!=index.end()&&*it->url==url?it->work:nullptr;
  };
  for(const auto&u:history){
    auto*w=findWork(u);if(!w)continue;
    auto&h=w->history;h.erase(std::remove(h.begin(),h.end(),u),h.end());h.insert(h.begin(),u);
  }
  for(const auto&u:saved){
    auto*w=findWork(u);if(!w)continue;
    auto&f=w->favorites;if(std::find(f.begin(),f.end(),u)==f.end())f.push_back(u);
  }
  // Only the offline branch needs global filename existence. Track exact
  // borrowed names of earlier attachments instead of scanning every work.
  const bool hasOffline=std::any_of(in.downloads.begin(),in.downloads.end(),[](const std::pair<string,string>&d){return !d.first.empty()&&(d.second.empty()||!starts(d.second,"https://"));});
  set<const string*,ByText> knownFiles;const string emptyChapter;
  for(size_t di=0;di<in.downloads.size();++di){
    const auto&kv=in.downloads[di];if(kv.first.empty())continue;
    const auto&chapter=di<in.downloadChapters.size()?in.downloadChapters[di]:emptyChapter;
    if(kv.second.empty()||!starts(kv.second,"https://")){
      if(knownFiles.find(&kv.first)==knownFiles.end()){AttachLocalDownload(lib,kv.first,chapter);knownFiles.insert(&kv.first);}
      continue;
    }
    auto*d=findWork(kv.second);if(!d)continue;
    auto dit=std::find(d->downloads.begin(),d->downloads.end(),kv.first);
    if(dit==d->downloads.end()){
      d->downloads.push_back(kv.first);d->downloadUrls.push_back(chapter);
    }else{
      const size_t idx=(size_t)(dit-d->downloads.begin());
      if(d->downloadUrls.size()<=idx)d->downloadUrls.resize(idx+1);
      if(d->downloadUrls[idx].empty()&&!chapter.empty())d->downloadUrls[idx]=chapter;
    }
    if(hasOffline)knownFiles.insert(&kv.first);
  }
  for (const auto &kv : lib.works) {
    report.works++;
    report.refs += (int)kv.second.refs.size();
    report.history += (int)kv.second.history.size();
    report.favorites += (int)kv.second.favorites.size();
    report.downloads += (int)kv.second.downloads.size();
  }
  return lib;
}
}}
