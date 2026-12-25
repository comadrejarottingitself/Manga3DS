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
#include <map>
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

inline string Serialize(const vector<Record> &in) {
  string out = "M3PROG\t1\n";
  for (size_t i = 0; i < in.size(); ++i) {
    const Record &r = in[i];
    if (!Valid(r)) continue;
    out += r.workKey + "\t" + r.chapterUrl + "\t" + string(1, r.provider) + "\t" +
           r.file + "\t" + std::to_string(r.page) + "\t" + std::to_string(r.count) +
           "\t" + std::to_string(r.stamp) + "\t" + r.evidence + "\n";
  }
  return out;
}

// Parses valid records. Malformed lines are returned in `bad` so the caller
// can preserve them for diagnosis instead of silently discarding data.
inline bool Parse(const string &text, vector<Record> &out, vector<string> &bad) {
  out.clear();
  bad.clear();
  size_t at = 0;
  bool header = false;
  while (at < text.size()) {
    size_t end = text.find('\n', at);
    if (end == string::npos) end = text.size();
    string line = text.substr(at, end - at);
    at = end + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;
    if (!header) {
      if (line != "M3PROG\t1") return false;
      header = true;
      continue;
    }
    vector<string> f;
    size_t p = 0;
    while (true) {
      size_t t = line.find('\t', p);
      f.push_back(line.substr(p, t == string::npos ? string::npos : t - p));
      if (t == string::npos) break;
      p = t + 1;
    }
    Record r;
    bool ok = f.size() >= 8;
    if (ok) {
      r.workKey = f[0];
      r.chapterUrl = f[1];
      r.provider = f[2].empty() ? 0 : f[2][0];
      r.file = f[3];
      r.page = atoi(f[4].c_str());
      r.count = atoi(f[5].c_str());
      r.stamp = strtoull(f[6].c_str(), nullptr, 10);
      r.evidence = f[7];
      ok = Valid(r);
    }
    if (ok) out.push_back(r);
    else bad.push_back(line);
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
  vector<Record> same;
  for (const auto &r : recs) {
    if (!Valid(r)) continue;
    if (std::find(workKeys.begin(), workKeys.end(), r.workKey) == workKeys.end()) continue;
    if (chap::Compare(chap::Parse(r.chapterUrl), target) != chap::Match::Same) continue;
    same.push_back(r);
  }
  if (same.empty()) return out;
  unsigned long long best = 0;
  for (const auto &r : same) best = std::max(best, r.stamp);
  vector<Record> top;
  for (const auto &r : same) if (r.stamp == best) top.push_back(r);
  if (top.size() > 1) {
    for (size_t i = 1; i < top.size(); ++i) {
      // Same stamp with a different position, provider or chapter URL cannot
      // be resolved deterministically: report ambiguity, never pick blindly.
      if (top[i].page != top[0].page || top[i].count != top[0].count ||
          top[i].file != top[0].file || top[i].provider != top[0].provider ||
          top[i].chapterUrl != top[0].chapterUrl) {
        out.ambiguous = true;
        return out;
      }
    }
  }
  out.found = true;
  out.rec = top[0];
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

// Rewrites record work keys through `canon` (old key -> new key), merging rows
// that collide after the rewrite. The newest stamp wins; no row is dropped
// unless it is an exact duplicate of a newer row for the same provider and
// equivalent chapter. Returns the number of rows rewritten or removed.
inline size_t MigrateWorkKeys(vector<Record> &recs, const std::map<string, string> &canon) {
  size_t changed = 0;
  for (auto &r : recs) {
    auto it = canon.find(r.workKey);
    if (it != canon.end() && it->second != r.workKey) {
      r.workKey = it->second;
      ++changed;
    }
  }
  if (!changed) return 0;
  vector<Record> out;
  out.reserve(recs.size());
  for (const auto &r : recs) {
    bool merged = false;
    for (auto &keep : out) {
      if (keep.workKey != r.workKey || keep.provider != r.provider) continue;
      if (chap::Compare(chap::Parse(keep.chapterUrl), chap::Parse(r.chapterUrl)) != chap::Match::Same)
        continue;
      if (r.stamp > keep.stamp) keep = r;
      merged = true;
      break;
    }
    if (!merged) out.push_back(r);
  }
  recs.swap(out);
  return changed;
}

// Upserts one provider record for a chapter. Existing other-provider records
// for the same chapter stay untouched (original bookmarks are never erased).
// R08E3: no FIFO eviction. User progress is not a disposable cache.
inline void Upsert(vector<Record> &recs, const Record &rec) {
  if (!Valid(rec)) return;
  const chap::Key target = chap::Parse(rec.chapterUrl);
  for (auto &r : recs) {
    if (r.workKey != rec.workKey) continue;
    if (r.provider != rec.provider) continue;
    if (chap::Compare(chap::Parse(r.chapterUrl), target) != chap::Match::Same) continue;
    r = rec;
    return;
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
