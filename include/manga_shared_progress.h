// Manga3DS R08E2 shared logical reading progress.
// Pure model: records are associated to a logical work key plus a chapter key,
// never only to a provider URL. The most recent reliable record wins; older
// per-provider bookmarks stay intact. Page counts differing across providers
// require explicit confirmation (approximate or start), never a silent reset.
#pragma once
#include "manga_parse.h"
#include "manga_chapters.h"
#include <algorithm>
#include <cstdlib>
#include <climits>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace m3 {
namespace prog {
using std::string;
using std::vector;

// R08E3: user progress is persistent data, not a cache. Records are never
// evicted to fit a budget: duplicate provider/chapter rows are merged instead.
// kMaxRecords stays only as a documented soft ceiling used by tools; the
// model keeps every valid record so no silent loss can happen at 600 rows.
static const size_t kMaxRecords = 600;     // historical name, no longer a limit
static const size_t kSoftCeiling = 4096;   // diagnostic threshold only
// Milliseconds through 9999-12-31. A corrupted UINT64_MAX-like stamp is
// not a newer reading event. Keep valid page data, but do not let impossible
// timestamps poison the global monotonic clock or beat a known-good marker.
static const unsigned long long kMaxProgressStamp=253402300799999ULL;
inline unsigned long long NextProgressStamp(unsigned long long previous,unsigned long long wall){
 if(previous>kMaxProgressStamp)previous=0;
 if(wall>kMaxProgressStamp)wall=0;
 if(wall>previous)return wall;
 return previous<kMaxProgressStamp?previous+1:previous;
}

struct Record {
  string workKey;    // stable logical work identity (pair-aware)
  string chapterUrl; // provider chapter URL
  char provider = 0;
  string file;       // "Online - <provider filename>"
  int page = -1;
  int count = 0;
  unsigned long long stamp = 0; // epoch ms / monotonic save sequence
  string evidence;   // e.g. pair+chap+bookmark, restore:shared
};

inline bool Valid(const Record &r) {
  if (r.workKey.empty() || r.chapterUrl.empty() || r.file.empty()) return false;
  if (!starts(r.chapterUrl, "https://")) return false;
  if (r.provider == 0 || r.page < 0 || r.count <= 0 || r.page >= r.count) return false;
  if (r.chapterUrl.find_first_of("\t\r\n") != string::npos) return false;
  if (r.file.find_first_of("\t\r\n") != string::npos) return false;
  return true;
}

// Fixed decimal widths avoid division on ARM for the reservation pass.
inline size_t ProgressDecimalWidth(unsigned long long n){
 if(n<10000000000ULL){if(n<100000ULL){if(n<100ULL)return n<10?1:2;return n<1000?3:n<10000?4:5;}if(n<10000000ULL)return n<1000000ULL?6:7;return n<100000000ULL?8:n<1000000000ULL?9:10;}
 if(n<1000000000000000ULL){if(n<1000000000000ULL)return n<100000000000ULL?11:12;return n<10000000000000ULL?13:n<100000000000000ULL?14:15;}
 if(n<100000000000000000ULL)return n<10000000000000000ULL?16:17;
 return n<1000000000000000000ULL?18:n<10000000000000000000ULL?19:20;
}
inline string Serialize(const vector<Record> &in) {
  string out = "M3PROG\t1\n";
  // A small pointer list avoids validating each URL twice. Reserve exactly
  // once, so large progress histories do not double a growing heap buffer.
  vector<const Record*> valid;valid.reserve(in.size());
  size_t need=out.size();
  for(const Record&r:in){
    if(!Valid(r))continue;
    valid.push_back(&r);
    need+=r.workKey.size()+r.chapterUrl.size()+r.file.size()+r.evidence.size()+9+
      ProgressDecimalWidth(r.page)+ProgressDecimalWidth(r.count)+ProgressDecimalWidth(r.stamp);
  }
  out.reserve(need);
  for(const Record* p:valid) {
    const Record& r=*p;
    // Append fields to the single output, avoiding a growing temporary row
    // and its repeated copies. The on-disk format and row order are exact.
    out.append(r.workKey);out.push_back('\t');
    out.append(r.chapterUrl);out.push_back('\t');
    out.push_back(r.provider);out.push_back('\t');
    out.append(r.file);out.push_back('\t');
    out.append(std::to_string(r.page));out.push_back('\t');
    out.append(std::to_string(r.count));out.push_back('\t');
    out.append(std::to_string(r.stamp));out.push_back('\t');
    out.append(r.evidence);out.push_back('\n');
  }
  return out;
}

// A corrupted SD row with hundreds of thousands of tabs must not produce
// hundreds of thousands of temporary std::strings. Keep only the eight
// legacy fields (extra fields after evidence were ignored by the old parser).
// If damage exceeds these conservative limits, reject the whole input so the
// caller preserves the original and can recover a validated backup; never
// silently keep a truncated record set.
static const size_t kMaxProgressRowBytes=16u*1024u;
static const size_t kMaxBadProgressRows=1024u;
static const size_t kMaxBadProgressBytes=256u*1024u;
inline bool ParseProgressUnsigned(const string&text,size_t start,size_t length,unsigned long long maxValue,unsigned long long&out){
 if(!length)return false;out=0;
 for(size_t i=0;i<length;++i){const char c=text[start+i];if(c<'0'||c>'9')return false;const unsigned d=(unsigned)(c-'0');if(out>maxValue/10||(out==maxValue/10&&d>maxValue%10))return false;out=out*10+d;}
 return true;
}
inline bool Parse(const string &text, vector<Record> &out, vector<string> &bad) {
  out.clear();bad.clear();
  const auto reject=[&](){vector<Record>().swap(out);vector<string>().swap(bad);return false;};
  size_t at=0,badBytes=0;bool header=false;
  while(at<text.size()){
    const size_t start=at;size_t end=text.find('\n',at);if(end==string::npos)end=text.size();at=end+1;
    if(end>start&&text[end-1]=='\r')--end;
    const size_t length=end-start;if(!length)continue;
    if(length>kMaxProgressRowBytes)return reject();
    if(!header){if(length!=8||text.compare(start,length,"M3PROG\t1")!=0)return reject();header=true;continue;}
    size_t positions[8]={},sizes[8]={},fields=0,p=start;
    while(fields<8){const size_t t=(size_t)(std::find(text.begin()+p,text.begin()+end,'\t')-text.begin());
      positions[fields]=p;sizes[fields]=t-p;++fields;if(t==end)break;p=t+1;
    }
    unsigned long long page=0,count=0,stamp=0;
    bool ok=fields==8&&sizes[2]>0&&ParseProgressUnsigned(text,positions[4],sizes[4],INT_MAX,page)&&ParseProgressUnsigned(text,positions[5],sizes[5],INT_MAX,count)&&ParseProgressUnsigned(text,positions[6],sizes[6],std::numeric_limits<unsigned long long>::max(),stamp);
    const bool suspectStamp=ok&&stamp>kMaxProgressStamp;
    if(ok){Record r;r.workKey.assign(text,positions[0],sizes[0]);r.chapterUrl.assign(text,positions[1],sizes[1]);r.provider=text[positions[2]];r.file.assign(text,positions[3],sizes[3]);r.page=(int)page;r.count=(int)count;r.stamp=suspectStamp?0:stamp;r.evidence.assign(text,positions[7],sizes[7]);ok=Valid(r);if(ok)out.push_back(std::move(r));}
    if(!ok||suspectStamp){if(bad.size()>=kMaxBadProgressRows||length>kMaxBadProgressBytes-badBytes)return reject();bad.emplace_back(text,start,length);badBytes+=length;}
  }
  return header;
}

struct Lookup {
  bool found = false;
  bool ambiguous = false;
  Record rec;
};

// Finds the newest record equivalent to `target` inside the same logical work.
// Equivalence uses chap::Compare (number, tag and part; unknown volume is
// compatible). If two records share the newest stamp with different targets,
// the result is ambiguous and nothing is restored automatically.
// R08E3: lookup accepts every known key of the work (canonical, previous
// single-provider keys and legacy "a-b" compound keys), so progress written
// before an alternate provider was discovered stays reachable.
inline Lookup FindLatest(const vector<Record> &recs, const vector<string> &workKeys,
                         const chap::Key &target) {
  Lookup out;
  const Record* best=nullptr;
  bool ambiguous=false;
  for(const auto&r:recs){
    if(std::find(workKeys.begin(),workKeys.end(),r.workKey)==workKeys.end()||!Valid(r))continue;
    if(best&&r.stamp<best->stamp)continue;
    if(chap::Compare(chap::Parse(r.chapterUrl),target)!=chap::Match::Same)continue;
    if(!best||r.stamp>best->stamp){best=&r;ambiguous=false;continue;}
    if(r.page!=best->page||r.count!=best->count||r.file!=best->file||
       r.provider!=best->provider||r.chapterUrl!=best->chapterUrl)ambiguous=true;
  }
  if(!best)return out;
  if(ambiguous){out.ambiguous=true;return out;}
  out.found=true;out.rec=*best;
  return out;
}

inline Lookup FindLatest(const vector<Record> &recs, const string &workKey,
                         const chap::Key &target) {
  return FindLatest(recs, vector<string>(1, workKey), target);
}

// R08E3 stable logical identity helpers.
// The canonical key of a work is the smallest single-provider identity key of
// its known refs. It never joins keys into a new string, so a key that was
// already canonical stays valid when another provider is discovered later;
// only a lexicographically smaller ref can re-canonicalise the work, and that
// case is migrated explicitly with MigrateWorkKeys().
inline string CanonicalKey(const vector<string> &singleKeys) {
  string best;
  for (const auto &k : singleKeys) if (!k.empty() && (best.empty() || k < best)) best = k;
  return best;
}

// R08E2 wrote "a-b" compound keys (sorted pair). They are still accepted and
// migrated so existing users do not lose progress on upgrade.
inline string LegacyPairKey(const string &a, const string &b) {
  if (a.empty() || b.empty() || a == b) return a.empty() ? b : a;
  string lo = a, hi = b;
  if (lo > hi) std::swap(lo, hi);
  return lo + "-" + hi;
}

// Rewrite only changed identities. Within affected destination works,
// coalesce exact same-provider chapter URLs by timestamp. Different URLs
// remain separate: chapter-number equivalence is not transitive when an
// unknown volume can match two different known volumes. Equal-time rows with
// differing positions must survive for FindLatest to report ambiguity.
inline size_t MigrateWorkKeys(vector<Record> &recs, const std::map<string, string> &canon) {
  size_t changed=0;
  std::set<string> affected;
  for(auto&r:recs){
    auto it=canon.find(r.workKey);
    if(it!=canon.end()&&it->second!=r.workKey){r.workKey=it->second;affected.insert(r.workKey);++changed;}
  }
  if(!changed)return 0;
  vector<unsigned char> keep(recs.size(),1);
  // Keys are indices into the stable, fully rewritten input. This avoids
  // allocating another copy of every URL and scanning unrelated histories.
  struct ByChapter {
    const vector<Record>* records;
    bool operator()(size_t a,size_t b) const {
      const auto&x=(*records)[a];const auto&y=(*records)[b];
      if(x.workKey!=y.workKey)return x.workKey<y.workKey;
      if(x.provider!=y.provider)return x.provider<y.provider;
      return x.chapterUrl<y.chapterUrl;
    }
  };
  struct Group {unsigned long long stamp=0;vector<size_t> survivors;};
  {
    std::map<size_t,Group,ByChapter> groups(ByChapter{&recs});
    for(size_t i=0;i<recs.size();++i){
      const auto&r=recs[i];if(!affected.count(r.workKey))continue;
      auto it=groups.find(i);
      if(it==groups.end()){
        Group g;g.stamp=r.stamp;g.survivors.push_back(i);groups.emplace(i,std::move(g));continue;
      }
      Group&g=it->second;
      if(r.stamp<g.stamp){keep[i]=0;continue;}
      if(r.stamp>g.stamp){
        for(size_t j:g.survivors)keep[j]=0;
        g.survivors.clear();g.stamp=r.stamp;g.survivors.push_back(i);continue;
      }
      bool duplicate=false;
      for(size_t j:g.survivors){
        const auto&old=recs[j];
        if(old.page==r.page&&old.count==r.count&&old.file==r.file&&old.evidence==r.evidence){duplicate=true;break;}
      }
      if(duplicate)keep[i]=0;
      else g.survivors.push_back(i);
    }
  }
  // Compact in place, moving only surviving records. Unaffected records keep
  // their relative order and bytes. No duplicate full-sized output vector.
  size_t next=0;
  for(size_t i=0;i<recs.size();++i)if(keep[i]){
    if(next!=i)recs[next]=std::move(recs[i]);
    ++next;
  }
  recs.resize(next);return changed;
}

// Upserts one provider record for a chapter. Existing other-provider records
// for the same chapter stay untouched (original bookmarks are never erased).
// R08E3: no FIFO eviction. User progress is not a disposable cache.
inline void Upsert(vector<Record> &recs, const Record &rec) {
  if (!Valid(rec)) return;
  // New reading evidence concerns this exact URL, not every number-equivalent
  // alias (unknown volume can match multiple distinct chapters).
  for(auto&r:recs){
    if(r.workKey!=rec.workKey||r.provider!=rec.provider||r.chapterUrl!=rec.chapterUrl)continue;
    if(r.stamp>rec.stamp)return;
    r=rec;return;
  }
  recs.push_back(rec);
}

inline int MapApprox(int page, int oldCount, int newCount) {
  if (oldCount <= 0 || newCount <= 0 || page < 0) return 0;
  long long p = ((long long)page * newCount + oldCount / 2) / oldCount;
  if (p < 0) p = 0;
  if (p >= newCount) p = newCount - 1;
  return (int)p;
}

struct Choice {
  int page = -1;
  int count = 0;
  bool valid = false;
  bool fromShared = false;
  bool conflict = false; // equal stamps with different positions: no auto
  string source;
};

// Chooses between the local per-provider bookmark and the newest shared record.
// R08E3: localStamp == 0 means "unknown local age" (no mtime on FAT32, marker
// without a stamp). An unknown age must never let an old shared record replace
// a readable local bookmark, so that case is a conflict, not a silent restore.
inline Choice Decide(int localPage, int localCount, unsigned long long localStamp,
                     bool haveShared, const Record &sh) {
  Choice c;
  const bool localValid = localPage >= 0 && localCount > 0 && localPage < localCount;
  const bool sharedValid = haveShared && Valid(sh);
  if (localValid && sharedValid && localStamp == sh.stamp &&
      (localPage != sh.page || localCount != sh.count || sh.file.empty())) {
    c.conflict = true;
    c.source = "conflict";
    return c;
  }
  if (localValid && sharedValid && localStamp == 0) {
    if (localPage == sh.page && localCount == sh.count) {
      // Same position: nothing to resolve, keep the local bookmark.
      c.page = localPage;
      c.count = localCount;
      c.valid = true;
      c.fromShared = false;
      c.source = "local";
      return c;
    }
    c.conflict = true;
    c.source = "conflict-unknown-age";
    return c;
  }
  if (sharedValid && (!localValid || sh.stamp > localStamp)) {
    c.page = sh.page;
    c.count = sh.count;
    c.valid = true;
    c.fromShared = true;
    c.source = "shared";
  } else if (localValid) {
    c.page = localPage;
    c.count = localCount;
    c.valid = true;
    c.fromShared = false;
    c.source = "local";
  } else if (sharedValid) {
    c.page = sh.page;
    c.count = sh.count;
    c.valid = true;
    c.fromShared = true;
    c.source = "shared";
  }
  return c;
}

} // namespace prog
} // namespace m3
