namespace m3 { namespace mig {
inline bool LoadOrMigrateBeforeChapter(Fs &fs, const LegacyInputs &legacy, uid::Library &lib,
                          Report &report) {
  report = Report();
  string existing;const auto state=fs.readChecked(kLibraryFile,existing);
  if(state==ReadState::Error){report.writable=false;report.notes+=" primary-unreadable";return false;}
  const string old=string(kLibraryFile)+".old";
  const auto preserveCorrupt=[&](const string&text){
    if(text.empty())return true;
    for(int n=1;n<=10;++n){const string target=string(kLibraryFile)+".corrupt"+(n==1?string():"."+std::to_string(n));string check;const auto st=fs.readChecked(target,check);
      if(st==ReadState::Valid&&check==text)return true;
      if(st==ReadState::Missing){if(fs.writeAtomic(target,text)&&fs.readChecked(target,check)==ReadState::Valid&&check==text){report.repaired=true;report.notes+=" corrupt-library";return true;}return false;}
    }
    return false;
  };
  uid::Library parsed;vector<string> skipped;
  bool usable=!existing.empty()&&uid::ParseLibrary(existing,parsed,&skipped)&&!(parsed.works.empty()&&!skipped.empty());
  if(!usable){
    // Free partial parses before reading another full library.
    parsed=uid::Library();vector<string>().swap(skipped);
    string backupText;const auto backupState=fs.readChecked(old,backupText);
    if(backupState==ReadState::Error){report.writable=false;report.notes+=" backup-unreadable";return false;}
    if(!backupText.empty()&&uid::ParseLibrary(backupText,parsed,&skipped)&&!(parsed.works.empty()&&!skipped.empty())){
      usable=true;report.notes+=" recovered-old";
      if(!preserveCorrupt(existing)){report.writable=false;report.notes+=" corrupt-preserve-failed";}
      else if(existing!=backupText&&!fs.restorePrimary(kLibraryFile,backupText)){report.writable=false;report.notes+=" restore-write-failed";}
      if(!existing.empty())report.repaired=true;
    }else{
      parsed=uid::Library();vector<string>().swap(skipped);
      // Both files are damaged or absent. Never rebuild over unpreserved data.
      if(!preserveCorrupt(existing)||!preserveCorrupt(backupText)){report.writable=false;report.notes+=" corrupt-preserve-failed";return false;}
    }
  }
  if(usable){
    lib=std::move(parsed);report.versionBefore=lib.version;report.idempotentHit=true;
    // Raw primary is no longer needed after parsing/recovery. Release it
    // before allocating any unknown-row preservation or legacy reconciliation.
    string().swap(existing);
    if(!skipped.empty()&&report.writable){
      string unknown;for(const auto&line:skipped)unknown+=line+"\n";
      string checked;if(!fs.writeAtomic(string(kLibraryFile)+".unknown",unknown)||fs.readChecked(string(kLibraryFile)+".unknown",checked)!=ReadState::Valid||checked!=unknown){report.writable=false;report.notes+=" unknown-preserve-failed";}
      else report.notes+=" preserved-unknown";
    }
    vector<string>().swap(skipped);
    // Retain a readable recovered model even when SD writes fail, but never
    // reconcile or permit future persistence until the primary is verified.
    if(report.writable){
      vector<string> historyFallback,savedFallback;
      if(legacy.history.empty()&&!legacy.historyProvided&&fs.exists("history"))historyFallback=Lines(fs.read("history"));
      if(legacy.saved.empty()&&!legacy.savedProvided&&fs.exists("saved"))savedFallback=Lines(fs.read("saved"));
      if(ReconcileLegacy(lib,legacy,report,legacy.history.empty()?&historyFallback:nullptr,
                         legacy.saved.empty()?&savedFallback:nullptr)&&!WriteAtomic(fs,kLibraryFile,uid::SerializeLibrary(lib)))report.notes+=" reconcile-write-failed";
      for(const char*name:{"history","saved"})BackupOnce(fs,name,report);
    }
    report.works=(int)lib.works.size();report.refs=report.history=report.favorites=report.downloads=0;
    for(const auto&kv:lib.works){report.refs+=(int)kv.second.refs.size();report.history+=(int)kv.second.history.size();report.favorites+=(int)kv.second.favorites.size();report.downloads+=(int)kv.second.downloads.size();}
    return true;
  }
  // Release the potentially large damaged-primary buffer before migration.
  string().swap(existing);
  for (const char *name : {"history", "saved", "feedP", "feedK", "feedR", "feedM",
                           "language", "contentLang", "prefEn", "prefEs", "prefRu",
                           "readerQuality02"})
    BackupOnce(fs, name, report);
  vector<string> historyFallback,savedFallback;
  if(legacy.history.empty()&&!legacy.historyProvided&&fs.exists("history"))historyFallback=Lines(fs.read("history"));
  if(legacy.saved.empty()&&!legacy.savedProvided&&fs.exists("saved"))savedFallback=Lines(fs.read("saved"));
  uid::Library built=BuildLibraryFromLegacyBeforeChapter(Lang::Es,legacy,report,
    legacy.history.empty()?&historyFallback:nullptr,legacy.saved.empty()?&savedFallback:nullptr);
  vector<string>().swap(historyFallback);vector<string>().swap(savedFallback);
  // Ensure every legacy download has its chapter URL metadata when known.
  for (size_t di = 0; di < legacy.downloads.size(); ++di) {
    const auto &kv = legacy.downloads[di];
    if (di < legacy.downloadChapters.size() && !legacy.downloadChapters[di].empty())
      for (auto &w : built.works) {
        auto it = std::find(w.second.downloads.begin(), w.second.downloads.end(), kv.first);
        if (it == w.second.downloads.end()) continue;
        const size_t idx = (size_t)(it - w.second.downloads.begin());
        if (w.second.downloadUrls.size() <= idx) w.second.downloadUrls.resize(idx + 1);
        if (w.second.downloadUrls[idx].empty()) w.second.downloadUrls[idx] = legacy.downloadChapters[di];
      }
  }
  const string text = uid::SerializeLibrary(built);
  {uid::Library check;
   if(!uid::ParseLibrary(text,check)){
    report.notes+=" validation-failed";return false;
   }
  } // validation copy released before writing/handing over the model

  if (!WriteAtomic(fs, kLibraryFile, text)) {
    report.notes += " write-failed";
    return false;
  }
  lib = std::move(built);
  report.migrated = true;
  report.versionAfter = kFormatVersion;
  report.versionBefore = report.versionBefore ? report.versionBefore : 1;
  return true;
}
}}
