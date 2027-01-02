namespace m3 { namespace mig {
inline bool RepairVerifiedDownloadsBefore(uid::Library &lib,const LegacyInputs &in){
 size_t count=0;
 for(size_t i=0;i<in.downloads.size()&&i<in.downloadVerified.size()&&i<in.downloadChapters.size();++i)
  if(in.downloadVerified[i])++count;
 if(!count||count>32768||!network_buffer_guard::Allow(0,count*160,32768u*160u,false))return false;
 struct ByText{bool operator()(const string*a,const string*b)const{return *a<*b;}};
 struct Owner {const string* id=nullptr;bool ambiguous=false;};
 map<const string*,Owner,ByText> owners;
 for(size_t i=0;i<in.downloads.size()&&i<in.downloadVerified.size()&&i<in.downloadChapters.size();++i){
  if(!in.downloadVerified[i])continue;
  const auto&d=in.downloads[i];const auto&c=in.downloadChapters[i];
  if(d.first.empty()||!series(d.second,base(d.second))||!chapterOf(c,d.second))continue;
  owners.emplace(&d.second,Owner());
 }
 if(owners.empty())return false;
 for(const auto&kv:lib.works)for(const auto&r:kv.second.refs){
  auto o=owners.find(&r.url);if(o==owners.end())continue;
  if(o->second.id&&*o->second.id!=kv.first)o->second.ambiguous=true;
  else o->second.id=&kv.first;
 }
 struct Target {const string* id=nullptr;const string* chapter=nullptr;bool conflict=false,present=false,seen=false;};
 map<const string*,Target,ByText> targets;
 for(size_t i=0;i<in.downloads.size()&&i<in.downloadVerified.size()&&i<in.downloadChapters.size();++i){
  if(!in.downloadVerified[i])continue;
  const auto&d=in.downloads[i];const auto&c=in.downloadChapters[i];
  if(d.first.empty()||!series(d.second,base(d.second))||!chapterOf(c,d.second))continue;
  const auto o=owners.find(&d.second);
  Target t;
  if(o!=owners.end()&&o->second.id&&!o->second.ambiguous){t.id=o->second.id;t.chapter=&c;}
  else t.conflict=true;
  auto result=targets.emplace(&d.first,t);
  if(!result.second){
   auto&old=result.first->second;
   if(t.conflict||old.conflict||!old.id||!t.id||*old.id!=*t.id||*old.chapter!=*t.chapter)old.conflict=true;
  }
 }
 // ReconcileLegacy attaches the verified target first. If it is absent
 // (e.g. ambiguous identity or allocation failure), remove nothing.
 for(const auto&kv:lib.works)for(const auto&f:kv.second.downloads){
  auto t=targets.find(&f);if(t!=targets.end()&&!t->second.conflict&&t->second.id&&*t->second.id==kv.first)t->second.present=true;
 }
 bool changed=false;
 for(auto&kv:lib.works){
  auto&w=kv.second;size_t dst=0;const size_t n=w.downloads.size();
  for(size_t i=0;i<n;++i){
   const auto it=targets.find(&w.downloads[i]);
   if(it!=targets.end()&&!it->second.conflict&&it->second.present){
    auto&t=it->second;
    if(*t.id!=kv.first||t.seen){changed=true;continue;}
    t.seen=true;
    if(i>=w.downloadUrls.size()||w.downloadUrls[i]!=*t.chapter){
     if(w.downloadUrls.size()<=i)w.downloadUrls.resize(i+1);
     w.downloadUrls[i]=*t.chapter;changed=true;
    }
   }
   if(dst!=i){
    w.downloads[dst]=std::move(w.downloads[i]);
    if(dst<w.downloadUrls.size()){
     if(i<w.downloadUrls.size())w.downloadUrls[dst]=std::move(w.downloadUrls[i]);
     else w.downloadUrls[dst].clear();
    }
   }
   ++dst;
  }
  if(dst!=n){w.downloads.resize(dst);if(w.downloadUrls.size()>dst)w.downloadUrls.resize(dst);}
 }
 return changed;
}
}}
