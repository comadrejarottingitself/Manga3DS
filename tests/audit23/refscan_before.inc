static void initUnifiedLibraryBeforeRefscan(){
 if(libraryReady)return;
 SdLibraryFs fs;
 mig::LegacyInputs in;
 // Both guarded lists have been consulted, even if unreadable/empty.
 // Do not let migration's pre-guard generic fallback reread and truncate them.
 in.historyProvided=in.savedProvided=true;
 auto hist=load("history"),saved=load("saved");
 for(const auto&u:hist){
  if(starts(u,"https://"))in.history.push_back(u);
  else {List ref=load("ref"+idof(u));if(!ref.empty())in.history.push_back(ref.front());}
 }
 for(const auto&u:saved)in.saved.push_back(u);
 bool filesComplete=false;List files=local(&filesComplete);
 in.downloadsUnique=filesComplete&&std::adjacent_find(files.begin(),files.end())==files.end();
 // The download owner and chapter are fields of the same ref record.
 // Keep a small, bounded startup-only lookup of successfully read primary
 // refs for the later directory sweep; never suppress fallback recovery.
 map<string,string> primaryRefs;
 size_t primaryRefBytes=0;
 for(const auto&f:files){
  const string key="ref"+idof(f);
  bool primaryComplete=false;auto ref=load(key,&primaryComplete);
  auto oldOwner=owners.find(f);
  if(oldOwner==owners.end())oldOwner=owners.emplace(f,ref.empty()?f:ref.front()).first;
  const string &o=oldOwner->second;
  string chapter;
  if(starts(o,"https://")&&ref.size()>1&&starts(ref[1],"https://"))chapter=ref[1];
  if(starts(o,"https://")){
   in.downloads.push_back(std::make_pair(f,o));in.downloadChapters.push_back(chapter);
   in.downloadVerified.push_back(filesComplete&&primaryComplete&&ref.size()==2&&ref[0]==o&&
     chapterOf(chapter,o)&&filename(o,chapter)==f);
  }
  if(!ref.empty()&&starts(ref[0],"https://")&&primaryComplete){
   const size_t cost=key.size()+ref[0].size()+96;
   if(primaryRefBytes+cost<=65536&&primaryRefs.emplace(key,ref[0]).second)
    primaryRefBytes+=cost;
  }
 }
 // Legacy ref* files not listed in downloads/history still carry valid URLs.
 if(DIR*d=opendir(paths::GetSdmcBase().c_str())){
  while(auto e=readdir(d)){
   string name=e->d_name;
   if(name.size()<=3||name.compare(0,3,"ref")!=0||name.find('.')!=string::npos)continue;
   const auto known=primaryRefs.find(name);
   if(known!=primaryRefs.end())in.refFiles.push_back(known->second);
   else {auto ref=load(name);if(!ref.empty()&&starts(ref[0],"https://"))in.refFiles.push_back(ref[0]);}
  }
  closedir(d);
 }
 map<string,string>().swap(primaryRefs); // no extra startup lookup retained
 const bool ok=mig::LoadOrMigrate(fs,in,libraryUnified,libraryReport);
 libraryReady=ok&&libraryReport.writable;
 // A crash/write failure after unlink can leave stale D records. A complete
 // SD scan repairs availability without deleting the user's read history,
 // favorites, source refs or progress. An unreadable SD never implies absence.
 if(libraryReady&&sddelete::ReconcileAvailability(libraryUnified,files,filesComplete)){
  libraryReport.downloads=0;
  for(const auto &kv:libraryUnified.works)libraryReport.downloads+=(int)kv.second.downloads.size();
  saveUnifiedLibrary();
 }
 audit19::httpf("library_migration ok=%d %s\n",ok?1:0,libraryReport.Summary().c_str());
 // Late discovery must not orphan progress written before the pairing.
 reconcileProgressKeys();
}
