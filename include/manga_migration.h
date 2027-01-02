// Manga3DS R08E persistence and safe migration. Pure logic with an abstract
// file system so it can be tested on the host with interruptions and corrupt
// inputs. Legacy files (0.1.1 and R08D line lists) are never destroyed.
#pragma once
#include "manga_grouping.h"
#include "manga_unified.h"
#include "shared/network_buffer_guard.h"
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace m3 {
namespace mig {
using std::map;
using std::set;
using std::string;
using std::vector;
using locale::Lang;

static const char *kLibraryFile = "libraryV2";
static const char *kBackupPrefix = "preR08E-";
static const int kFormatVersion = 2;

enum class ReadState { Missing, Valid, Error };
struct Fs {
  virtual ~Fs() {}
  virtual bool exists(const string &name) = 0;
  virtual string read(const string &name) = 0;
  virtual bool writeAtomic(const string &name, const string &content) = 0;
  virtual bool remove(const string &name) = 0;
  virtual ReadState readChecked(const string&name,string&out){out.clear();if(!exists(name))return ReadState::Missing;out=read(name);return ReadState::Valid;}
  // Recovery is different from a normal save: do not rotate a damaged
  // primary over the only valid backup. Native SD overrides this method.
  // The actual SD implementation can verify and replace via bounded streams
  // instead of the generic in-memory fault-injection transaction below.
  virtual bool replaceVerified(const string&,const string&,bool&handled){handled=false;return false;}
  virtual bool restorePrimary(const string&name,const string&content){string check;return writeAtomic(name,content)&&readChecked(name,check)==ReadState::Valid&&check==content;}
};

struct Report {
  int versionBefore = 0;
  int versionAfter = kFormatVersion;
  bool migrated = false;
  bool backup = false;
  bool repaired = false;
  bool idempotentHit = false;
  bool writable = true;
  int works = 0, refs = 0, history = 0, favorites = 0, downloads = 0;
  string notes;

  string Summary() const {
    string s = "library version_before=" + std::to_string(versionBefore) +
               " version_after=" + std::to_string(versionAfter) +
               " migrated=" + (migrated ? "1" : "0") +
               " repaired=" + (repaired ? "1" : "0") +
               " backup=" + (backup ? "1" : "0") +
               " writable=" + (writable ? "1" : "0") +
               " idempotent=" + (idempotentHit ? "1" : "0") +
               " works=" + std::to_string(works) +
               " refs=" + std::to_string(refs) +
               " history=" + std::to_string(history) +
               " favorites=" + std::to_string(favorites) +
               " downloads=" + std::to_string(downloads);
    if (!notes.empty()) s += " notes=" + notes;
    return s;
  }
};

inline vector<string> Lines(const string &text) {
  vector<string> out;
  size_t at = 0;
  while (at < text.size()) {
    size_t end = text.find('\n', at);
    if (end == string::npos) end = text.size();
    string line = text.substr(at, end - at);
    at = end + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (!line.empty()) out.push_back(line);
  }
  return out;
}

// Writes atomically: temp file, read-back validation, backup, then swap.
// R08E3 guarantees:
//  - the previous primary is copied to ".old" BEFORE the primary is touched;
//  - a failed backup write aborts the save instead of destroying the only
//    valid backup (R08E2 removed ".old" first and ignored the result);
//  - a failed primary write rolls back to the backup and returns false;
//  - the caller always learns the real result, nothing is reported as saved
//    when it is not.
inline bool WriteAtomic(Fs &fs, const string &name, const string &content) {
  bool handled=false;const bool nativeResult=fs.replaceVerified(name,content,handled);if(handled)return nativeResult;
  const string tmp=name+".new",old=name+".old";
  string prev,check;const auto state=fs.readChecked(name,prev);
  if(state==ReadState::Error)return false;
  if(state==ReadState::Valid&&prev==content)return true;
  if(!fs.writeAtomic(tmp,content)){fs.remove(tmp);return false;}
  if(fs.readChecked(tmp,check)!=ReadState::Valid||check!=content){fs.remove(tmp);return false;}
  bool haveBackup=false;
  if(state==ReadState::Valid&&!prev.empty()){
    const auto oldState=fs.readChecked(old,check);
    if(oldState==ReadState::Error){fs.remove(tmp);return false;}
    if(oldState==ReadState::Valid&&check==prev)haveBackup=true;
    else if(!fs.writeAtomic(old,prev)||fs.readChecked(old,check)!=ReadState::Valid||check!=prev){fs.remove(tmp);return false;}
    else haveBackup=true;
  }
  if(!fs.writeAtomic(name,content)||fs.readChecked(name,check)!=ReadState::Valid||check!=content){
    if(haveBackup)fs.restorePrimary(name,prev);
    fs.remove(tmp);return false;
  }
  fs.remove(tmp);return true;
}

inline string BackupName(const string &legacy) { return string(kBackupPrefix) + legacy; }

// Identity for a download that has no provider URL (offline CBZ). It never
// invents a URL and never depends on the current content language.
inline string LocalWorkId(const string &file) { return "Wlocal-" + uid::FnvHex(file); }

inline bool DownloadKnown(const uid::Library &lib, const string &file) {
  for (const auto &kv : lib.works)
    for (const auto &d : kv.second.downloads)
      if (d == file) return true;
  return false;
}

inline void AttachLocalDownload(uid::Library &lib, const string &file, const string &chapter) {
  const string id = LocalWorkId(file);
  auto it = lib.works.find(id);
  if (it == lib.works.end()) {
    uid::Work w;
    w.id = id;
    w.lang = Lang::Es; // neutral: local files are not attached to a language
    w.canonicalTitle = file;
    w.normKey = file;
    w.downloads.push_back(file);
    w.downloadUrls.push_back(chapter);
    lib.works[id] = w;
    return;
  }
  uid::Work &w = it->second;
  auto di = std::find(w.downloads.begin(), w.downloads.end(), file);
  if (di == w.downloads.end()) {
    w.downloads.push_back(file);
    w.downloadUrls.push_back(chapter);
  } else {
    const size_t idx = (size_t)(di - w.downloads.begin());
    if (w.downloadUrls.size() <= idx) w.downloadUrls.resize(idx + 1);
    if (w.downloadUrls[idx].empty() && !chapter.empty()) w.downloadUrls[idx] = chapter;
  }
}

// Creates a backup copy of a legacy file, once. Returns true if copied now.
inline bool BackupOnce(Fs &fs, const string &legacy, Report &report) {
  if (!fs.exists(legacy)) return false;
  const string bak = BackupName(legacy);
  if (fs.exists(bak)) return false;
  string data;if(fs.readChecked(legacy,data)!=ReadState::Valid)return false;
  if (fs.writeAtomic(bak,data)) { report.backup = true; return true; }
  return false;
}

inline string UrlSlugTitleKey(const string &url) {
  const string key = grp::SeriesKey(url);
  return key;
}

struct Seed {
  string url;
  string title;
};
struct LegacyInputs {
  vector<string> history;   // URLs or local files in read order
  vector<string> saved;     // favorite series URLs
  vector<std::pair<string, string>> downloads; // file, owner/url
  vector<string> downloadChapters; // parallel chapter URL (or empty)
  vector<unsigned char> downloadVerified; // canonical local filename + validated primary ref, complete scan
  vector<string> refFiles;  // auxiliary ref entries not listed in history
  bool historyProvided=false,savedProvided=false; // caller used authoritative bounded list reader
  bool downloadsUnique=false; // caller verified complete scan has no repeated filename
};

// Groups legacy URLs conservatively: same content language, different
// providers and an equal normalized slug key. Anything else stays separate.
inline uid::Library BuildLibraryFromLegacy(Lang uiFallback, const LegacyInputs &in,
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
    const auto&supplied=di<in.downloadChapters.size()?in.downloadChapters[di]:emptyChapter;
    // Offline has no proven provider. The exact owner index below contains
    // only series already validated at construction, so check chapter
    // ownership once without reparsing the valid series unnecessarily.
    if(kv.second.empty()||!starts(kv.second,"https://")){
      if(knownFiles.find(&kv.first)==knownFiles.end()){AttachLocalDownload(lib,kv.first,emptyChapter);knownFiles.insert(&kv.first);}
      continue;
    }
    auto*d=findWork(kv.second);if(!d)continue;
    const auto&chapter=!supplied.empty()&&chapterOf(supplied,kv.second)&&
      supplied.find("..")==string::npos&&supplied.find_first_of("'\"\\\t\r\n")==string::npos?supplied:emptyChapter;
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

// Finds an existing work that already holds the same URL or a compatible ref
// (different provider, same content language, same slug key). Returns empty
// when there is no candidate or more than one: ambiguity never auto-attaches.
inline string CompatibleWork(const uid::Library &lib, const string &url) {
  const char p = providerOf(url);
  const Lang lang = locale::ProviderLang(p);
  string found;
  int hits = 0;
  for (const auto &kv : lib.works) {
    const uid::Work &w = kv.second;
    if (w.lang != lang) continue;
    bool hit = false;
    for (const auto &r : w.refs) {
      if (r.url == url) return kv.first;
      if (grp::ReliableAlternate(r.url, url)) { hit = true; break; }
    }
    if (hit) { found = kv.first; ++hits; }
  }
  return hits == 1 ? found : "";
}

// Loads the unified library. If missing, legacy or corrupt, runs the safe
// idempotent migration: backup legacy files, build the model, validate the
// serialized result, swap atomically and keep every original file intact.
// Returns the work containing `url`, creating a single-ref work if needed.
// A URL whose provider is compatible with an existing work (same language and
// slug key, different provider) is attached to that work as a new ref instead
// of creating a duplicate work (R08E3, OpenCode P1-1). The work id is kept so
// existing history, favorites and downloads stay linked.
inline string WorkForUrl(uid::Library &lib, const string &url) {
  if (url.empty() || !series(url, base(url))) return "";
  for (const auto &kv : lib.works)
    for (const auto &r : kv.second.refs)
      if (r.url == url) return kv.first;
  const string compatible = CompatibleWork(lib, url);
  if (!compatible.empty()) {
    uid::Work &w = lib.works[compatible];
    uid::Ref nr;
    nr.provider = providerOf(url);
    nr.url = url;
    nr.slug = uid::ProviderSlug(url);
    uid::AddRef(w, nr);
    return compatible;
  }
  uid::Work w;
  w.lang = locale::ProviderLang(providerOf(url));
  w.normKey = grp::SeriesKey(url);
  w.canonicalTitle = uid::ProviderSlug(url);
  uid::Ref r;
  r.provider = providerOf(url);
  r.url = url;
  r.slug = uid::ProviderSlug(url);
  uid::AddRef(w, r);
  w.id = uid::WorkIdForWork(w);
  lib.works[w.id] = w;
  return w.id;
}

// A canonical filename bound to a verified primary ref and a complete
// directory scan proves exactly which logical work owns this local download.
// Correct only D availability records; never remove a work, history,
// favorites, references, progress or the actual file. Unproven / ambiguous
// associations remain unchanged. Borrow immutable keys to avoid URL copies.
inline bool RepairVerifiedDownloads(uid::Library &lib,const LegacyInputs &in){
 size_t count=0;
 for(size_t i=0;i<in.downloads.size()&&i<in.downloadVerified.size()&&i<in.downloadChapters.size();++i)
  if(in.downloadVerified[i])++count;
 if(!count||count>32768||!network_buffer_guard::Allow(0,count*160,32768u*160u,false))return false;
 // Flat scoped indices keep borrowed string identities immutable and
 // eliminate a malloc/free pair per entry. Validate each proof only once.
 struct Owner {const string* url=nullptr;const string* id=nullptr;bool ambiguous=false;};
 vector<size_t> valid;valid.reserve(count);
 vector<Owner> owners;owners.reserve(count);
 for(size_t i=0;i<in.downloads.size()&&i<in.downloadVerified.size()&&i<in.downloadChapters.size();++i){
  if(!in.downloadVerified[i])continue;
  const auto&d=in.downloads[i];const auto&c=in.downloadChapters[i];
  if(d.first.empty()||!series(d.second,base(d.second))||!chapterOf(c,d.second))continue;
  valid.push_back(i);Owner o;o.url=&d.second;owners.push_back(o);
 }
 if(owners.empty())return false;
 std::sort(owners.begin(),owners.end(),[](const Owner&a,const Owner&b){return *a.url<*b.url;});
 owners.erase(std::unique(owners.begin(),owners.end(),[](const Owner&a,const Owner&b){return *a.url==*b.url;}),owners.end());
 const auto findOwner=[&](const string&u)->Owner*{
  auto it=std::lower_bound(owners.begin(),owners.end(),u,[](const Owner&o,const string&v){return *o.url<v;});
  return it!=owners.end()&&*it->url==u?&*it:nullptr;
 };
 for(const auto&kv:lib.works)for(const auto&r:kv.second.refs){
  auto*o=findOwner(r.url);if(!o)continue;
  if(o->id&&*o->id!=kv.first)o->ambiguous=true;
  else o->id=&kv.first;
 }
 struct Target {const string* file=nullptr;const string* id=nullptr;const string* chapter=nullptr;bool conflict=false,present=false,seen=false;};
 vector<Target> targets;targets.reserve(valid.size());
 for(size_t i:valid){
  const auto&d=in.downloads[i];const auto&c=in.downloadChapters[i];
  const auto*o=findOwner(d.second);
  Target t;t.file=&d.first;
  if(o&&o->id&&!o->ambiguous){t.id=o->id;t.chapter=&c;}
  else t.conflict=true;
  targets.push_back(t);
 }
 std::sort(targets.begin(),targets.end(),[](const Target&a,const Target&b){return *a.file<*b.file;});
 size_t used=0;
 for(size_t i=0;i<targets.size();++i){
  const auto&t=targets[i];
  if(used&&*targets[used-1].file==*t.file){
   auto&old=targets[used-1];
   if(t.conflict||old.conflict||!old.id||!t.id||*old.id!=*t.id||*old.chapter!=*t.chapter)old.conflict=true;
  }else{if(used!=i)targets[used]=t;++used;}
 }
 targets.resize(used);
 const auto findTarget=[&](const string&f)->Target*{
  auto it=std::lower_bound(targets.begin(),targets.end(),f,[](const Target&t,const string&v){return *t.file<v;});
  return it!=targets.end()&&*it->file==f?&*it:nullptr;
 };
 // ReconcileLegacy attaches the verified target first. If it is absent
 // (e.g. ambiguous identity or allocation failure), remove nothing.
 for(const auto&kv:lib.works)for(const auto&f:kv.second.downloads){
  auto*t=findTarget(f);if(t&&!t->conflict&&t->id&&*t->id==kv.first)t->present=true;
 }
 bool changed=false;
 for(auto&kv:lib.works){
  auto&w=kv.second;size_t dst=0;const size_t n=w.downloads.size();
  for(size_t i=0;i<n;++i){
   auto*it=findTarget(w.downloads[i]);
   if(it&&!it->conflict&&it->present){
    auto&t=*it;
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

// Adds valid legacy entries missing from libraryV2 without removing anything.
// Entries deleted by the app are also removed from legacy lists, so deleted
// favorites are not resurrected; new legacy data after a migration is adopted.
inline bool ReconcileLegacy(uid::Library &lib, const LegacyInputs &in, Report &report,
                            const vector<string>* historyOverride=nullptr,
                            const vector<string>* savedOverride=nullptr) {
  bool changed = false;
  const auto& history=historyOverride?*historyOverride:in.history;
  const auto& saved=savedOverride?*savedOverride:in.saved;
  // A normal boot already knows almost every legacy ref. Index exact
  // identities in the same ordered work traversal as WorkForUrl. Pointers
  // borrow immutable strings only while no ref mutation is possible. The
  // native toolchain builds this file in C++11 mode.
  struct TextLess { bool operator()(const string *a,const string *b) const { return *a < *b; } };
  map<const string*,const string*,TextLess> known;
  // Small/empty legacy lists don't justify building an index.
  bool indexed = history.size() + saved.size() + in.refFiles.size() + in.downloads.size() >= 16;
  size_t scanned = 0;
  if (indexed) for (const auto &kv : lib.works) {
    for (const auto &r : kv.second.refs) {
      if (++scanned > 4000) { indexed = false; break; }
      known.emplace(&r.url, &kv.first); // first matching work ID wins
    }
    if (!indexed) break;
  }
  auto disableIndex = [&](){ known.clear(); indexed = false; };
  if (!indexed) disableIndex();
  auto workFor = [&](const string &url)->string {
    if (indexed) {
      auto it = known.find(&url);
      if (it != known.end()) return *it->second;
      // A new work/ref could change identities (or replace a work on an
      // ID collision). Drop pointers before the original mutating path.
      disableIndex();
    }
    return WorkForUrl(lib, url);
  };
  for (auto it = history.rbegin(); it != history.rend(); ++it) {
    const string &u = *it;
    if (u.empty() || !starts(u, "https://") || !series(u, base(u))) continue;
    const string id = workFor(u);
    if (id.empty()) continue;
    auto &h = lib.works[id].history;
    if (std::find(h.begin(), h.end(), u) == h.end()) {
      h.insert(h.begin(), u);
      changed = true;
      report.notes += " legacy-history";
    }
  }
  for (const auto &u : saved) {
    if (u.empty() || !starts(u, "https://") || !series(u, base(u))) continue;
    const string id = workFor(u);
    if (id.empty()) continue;
    auto &f = lib.works[id].favorites;
    if (std::find(f.begin(), f.end(), u) == f.end()) {
      f.push_back(u);
      changed = true;
      report.notes += " legacy-favorite";
    }
  }
  for (const auto &u : in.refFiles) {
    if (u.empty() || !starts(u, "https://") || !series(u, base(u))) continue;
    bool exists = indexed && known.find(&u) != known.end();
    if (!indexed)
      for (const auto &kv : lib.works)
        for (const auto &r : kv.second.refs)
          if (r.url == u) { exists = true; break; }
    if (exists) continue;
    const string id = workFor(u);
    if (!id.empty()) {
      changed = true;
      report.notes += " legacy-ref";
    }
  }
  for (size_t di = 0; di < in.downloads.size(); ++di) {
    const auto &kv = in.downloads[di];
    if (kv.first.empty()) continue;
    const bool online = !kv.second.empty() && starts(kv.second, "https://") &&
                        series(kv.second, base(kv.second));
    if (!online) {
      // Offline file: keep it reachable without inventing a URL.
      if (!DownloadKnown(lib, kv.first)) {
        disableIndex();
        AttachLocalDownload(lib, kv.first, di < in.downloadChapters.size() ? in.downloadChapters[di] : "");
        changed = true;
        report.notes += " legacy-local-download";
      }
      continue;
    }
    const string id = workFor(kv.second);
    if (id.empty()) continue;
    auto &w = lib.works[id];
    auto diIt = std::find(w.downloads.begin(), w.downloads.end(), kv.first);
    const string chapter = di < in.downloadChapters.size() ? in.downloadChapters[di] : "";
    if (diIt == w.downloads.end()) {
      w.downloads.push_back(kv.first);
      w.downloadUrls.push_back(chapter);
      changed = true;
      report.notes += " legacy-download";
    } else {
      const size_t idx = (size_t)(diIt - w.downloads.begin());
      if ((idx >= w.downloadUrls.size() || w.downloadUrls[idx].empty()) && !chapter.empty()) {
        if (w.downloadUrls.size() <= idx) w.downloadUrls.resize(idx + 1);
        w.downloadUrls[idx] = chapter;
        changed = true;
      }
    }
  }
  if(RepairVerifiedDownloads(lib,in)){changed=true;report.notes+=" verified-download-identity";}
  return changed;
}

inline bool LoadOrMigrate(Fs &fs, const LegacyInputs &legacy, uid::Library &lib,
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
  uid::Library built=BuildLibraryFromLegacy(Lang::Es,legacy,report,
    legacy.history.empty()?&historyFallback:nullptr,legacy.saved.empty()?&savedFallback:nullptr);
  vector<string>().swap(historyFallback);vector<string>().swap(savedFallback);
  // Construction already attaches each explicit chapter to its exact work.
  // A second filename-only scan was both quadratic and could fill a
  // different work's empty chapter with the wrong source. Only positively
  // verified canonical files can repair duplicate download availability.
  if(!legacy.downloadsUnique&&RepairVerifiedDownloads(built,legacy)){
    report.downloads=0;for(const auto&kv:built.works)report.downloads+=(int)kv.second.downloads.size();
    report.notes+=" verified-download-identity";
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

inline bool UpdateHistory(uid::Library &lib, const string &url, size_t maxEntries = 300) {
  if (url.empty() || !series(url, base(url))) return false;
  bool changed = false;
  // Find the work containing this ref.
  string id;
  for (const auto &kv : lib.works)
    for (const auto &r : kv.second.refs)
      if (r.url == url) { id = kv.first; break; }
  if (id.empty()) {
    uid::Work w;
    w.lang = locale::ProviderLang(providerOf(url));
    w.normKey = grp::SeriesKey(url);
    w.canonicalTitle = uid::ProviderSlug(url);
    uid::Ref r;
    r.provider = providerOf(url);
    r.url = url;
    r.slug = uid::ProviderSlug(url);
    uid::AddRef(w, r);
    w.id = uid::WorkIdForWork(w);
    lib.works[w.id] = w;
    id = w.id;
    changed = true;
  }
  auto &h = lib.works[id].history;
  if (h.empty() || h.front() != url) {
    h.erase(std::remove(h.begin(), h.end(), url), h.end());
    h.insert(h.begin(), url);
    if (h.size() > maxEntries) h.resize(maxEntries);
    changed = true;
  }
  return changed;
}

inline bool ToggleFavorite(uid::Library &lib, const string &url) {
  if (url.empty() || !series(url, base(url))) return false;
  string id;
  for (const auto &kv : lib.works)
    for (const auto &r : kv.second.refs)
      if (r.url == url) { id = kv.first; break; }
  if (id.empty()) {
    uid::Work w;
    w.lang = locale::ProviderLang(providerOf(url));
    w.normKey = grp::SeriesKey(url);
    w.canonicalTitle = uid::ProviderSlug(url);
    uid::Ref r;
    r.provider = providerOf(url);
    r.url = url;
    r.slug = uid::ProviderSlug(url);
    uid::AddRef(w, r);
    w.id = uid::WorkIdForWork(w);
    lib.works[w.id] = w;
    id = w.id;
    auto &f = lib.works[id].favorites;
    f.push_back(url);
    return true;
  }
  auto &f = lib.works[id].favorites;
  auto it = std::find(f.begin(), f.end(), url);
  if (it != f.end()) { f.erase(it); return true; }
  f.push_back(url);
  return true;
}

// Returns true only when the library actually changed, so callers do not
// rewrite libraryV2 on every open (R08E3 persistence cost reduction).
inline bool AttachDownload(uid::Library &lib, const string &file, const string &ownerUrl,
                           const string &chapterUrl = "") {
  if (file.empty() || ownerUrl.empty() || !series(ownerUrl, base(ownerUrl))) return false;
  const string id = WorkForUrl(lib, ownerUrl);
  if (id.empty()) return false;
  auto &w = lib.works[id];
  auto it = std::find(w.downloads.begin(), w.downloads.end(), file);
  if (it == w.downloads.end()) {
    w.downloads.push_back(file);
    w.downloadUrls.push_back(chapterUrl);
    return true;
  }
  const size_t idx = (size_t)(it - w.downloads.begin());
  if (w.downloadUrls.size() <= idx) { w.downloadUrls.resize(idx + 1); return true; }
  if (w.downloadUrls[idx].empty() && !chapterUrl.empty()) {
    w.downloadUrls[idx] = chapterUrl;
    return true;
  }
  return false;
}

inline bool SaveLibrary(Fs &fs, const uid::Library &lib) {
  return WriteAtomic(fs, kLibraryFile, uid::SerializeLibrary(lib));
}

} // namespace mig
} // namespace m3
