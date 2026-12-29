// Manga3DS R08E persistence and safe migration. Pure logic with an abstract
// file system so it can be tested on the host with interruptions and corrupt
// inputs. Legacy files (0.1.1 and R08D line lists) are never destroyed.
#pragma once
#include "manga_grouping.h"
#include "manga_unified.h"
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

struct Fs {
  virtual ~Fs() {}
  virtual bool exists(const string &name) = 0;
  virtual string read(const string &name) = 0;
  virtual bool writeAtomic(const string &name, const string &content) = 0;
  virtual bool remove(const string &name) = 0;
};

struct Report {
  int versionBefore = 0;
  int versionAfter = kFormatVersion;
  bool migrated = false;
  bool backup = false;
  bool repaired = false;
  bool idempotentHit = false;
  int works = 0, refs = 0, history = 0, favorites = 0, downloads = 0;
  string notes;

  string Summary() const {
    string s = "library version_before=" + std::to_string(versionBefore) +
               " version_after=" + std::to_string(versionAfter) +
               " migrated=" + (migrated ? "1" : "0") +
               " repaired=" + (repaired ? "1" : "0") +
               " backup=" + (backup ? "1" : "0") +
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
  const string tmp = name + ".new";
  const string old = name + ".old";
  if (fs.exists(name)) {
    const string cur = fs.read(name);
    if (cur == content) return true;
  }
  if (!fs.writeAtomic(tmp, content)) { fs.remove(tmp); return false; }
  if (!fs.exists(tmp) || fs.read(tmp) != content) { fs.remove(tmp); return false; }
  bool haveBackup = false;
  if (fs.exists(name)) {
    const string prev = fs.read(name);
    if (prev.empty()) {
      haveBackup = false;
    } else if (fs.exists(old) && fs.read(old) == prev) {
      haveBackup = true; // already the last valid version
    } else if (!fs.writeAtomic(old, prev) || !fs.exists(old) || fs.read(old) != prev) {
      // Cannot secure the previous version: keep it as primary and give up.
      fs.remove(tmp);
      return false;
    } else {
      haveBackup = true;
    }
  }
  if (!fs.writeAtomic(name, content) || !fs.exists(name) || fs.read(name) != content) {
    if (haveBackup) fs.writeAtomic(name, fs.read(old));
    fs.remove(tmp);
    return false;
  }
  fs.remove(tmp);
  return true;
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
  if (fs.writeAtomic(bak, fs.read(legacy))) { report.backup = true; return true; }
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
  vector<string> refFiles;  // auxiliary ref entries not listed in history
};

// Groups legacy URLs conservatively: same content language, different
// providers and an equal normalized slug key. Anything else stays separate.
inline uid::Library BuildLibraryFromLegacy(Lang uiFallback, const LegacyInputs &in,
                                           Report &report) {
  (void)uiFallback;
  uid::Library lib;
  vector<string> urls;
  auto addUnique = [&](const string &u) {
    if (u.empty() || !starts(u, "https://")) return;
    if (!series(u, base(u))) return;
    if (std::find(urls.begin(), urls.end(), u) == urls.end()) urls.push_back(u);
  };
  for (const auto &u : in.history) addUnique(u);
  for (const auto &u : in.saved) addUnique(u);
  for (const auto &kv : in.downloads) addUnique(kv.second);
  for (const auto &u : in.refFiles) addUnique(u);

  // Cluster by normalized slug key only when providers differ within the
  // same content language. More than two providers can never happen for the
  // fixed provider map, so any extra candidate stays ungrouped.
  map<string, vector<string>> byKey;
  for (const auto &u : urls) {
    const string k = grp::SeriesKey(u);
    if (k.empty()) continue;
    byKey[k].push_back(u);
  }
  set<string> placed;
  // First pass: deterministic order by original URL order.
  vector<string> primaries;
  for (const auto &u : urls) {
    if (placed.count(u)) continue;
    uid::Work w;
    w.lang = locale::ProviderLang(providerOf(u));
    w.normKey = grp::SeriesKey(u);
    w.canonicalTitle = uid::ProviderSlug(u);
    uid::Ref r;
    r.provider = providerOf(u);
    r.url = u;
    r.slug = uid::ProviderSlug(u);
    uid::AddRef(w, r);
    placed.insert(u);
    const auto &cluster = byKey[w.normKey];
    // Ambiguous cluster: more than one candidate from the same provider.
    // Never auto-merge such works; keep every candidate separate.
    map<char, int> providerCounts;
    for (const auto &x : cluster) providerCounts[providerOf(x)]++;
    bool ambiguous = false;
    for (const auto &kv : providerCounts) if (kv.second > 1) ambiguous = true;
    for (const auto &other : cluster) {
      if (ambiguous || other == u || placed.count(other)) continue;
      if (!grp::ReliableAlternate(u, other)) continue;
      if (providerCounts[providerOf(other)] != 1) continue;
      uid::Ref o;
      o.provider = providerOf(other);
      o.url = other;
      o.slug = uid::ProviderSlug(other);
      uid::AddRef(w, o);
      placed.insert(other);
    }
    w.id = uid::WorkIdForWork(w);
    lib.works[w.id] = w;
    primaries.push_back(w.id);
  }
  // Map each URL to its work id.
  auto findWork = [&](const string &url) -> string {
    for (const auto &kv : lib.works)
      for (const auto &r : kv.second.refs)
        if (r.url == url) return kv.first;
    return "";
  };
  for (const auto &u : in.history) {
    const string id = findWork(u);
    if (id.empty()) continue;
    auto &h = lib.works[id].history;
    h.erase(std::remove(h.begin(), h.end(), u), h.end());
    h.insert(h.begin(), u);
  }
  for (const auto &u : in.saved) {
    const string id = findWork(u);
    if (id.empty()) continue;
    auto &f = lib.works[id].favorites;
    if (std::find(f.begin(), f.end(), u) == f.end()) f.push_back(u);
  }
  for (size_t di = 0; di < in.downloads.size(); ++di) {
    const auto &kv = in.downloads[di];
    const string chapter = di < in.downloadChapters.size() ? in.downloadChapters[di] : "";
    if (kv.first.empty()) continue;
    // R08E3: an offline CBZ without URL stays accessible as its own local work.
    if (kv.second.empty() || !starts(kv.second, "https://")) {
      if (!DownloadKnown(lib, kv.first)) AttachLocalDownload(lib, kv.first, chapter);
      continue;
    }
    const string id = findWork(kv.second);
    if (id.empty()) continue;
    auto &d = lib.works[id];
    auto dit = std::find(d.downloads.begin(), d.downloads.end(), kv.first);
    if (dit == d.downloads.end()) {
      d.downloads.push_back(kv.first);
      d.downloadUrls.push_back(chapter);
    } else {
      const size_t idx = (size_t)(dit - d.downloads.begin());
      if (d.downloadUrls.size() <= idx) d.downloadUrls.resize(idx + 1);
      if (d.downloadUrls[idx].empty() && !chapter.empty()) d.downloadUrls[idx] = chapter;
    }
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

// Adds valid legacy entries missing from libraryV2 without removing anything.
// Entries deleted by the app are also removed from legacy lists, so deleted
// favorites are not resurrected; new legacy data after a migration is adopted.
inline bool ReconcileLegacy(uid::Library &lib, const LegacyInputs &in, Report &report) {
  bool changed = false;
  // A normal boot already knows almost every legacy ref. Index exact
  // identities in the same ordered work traversal as WorkForUrl. Pointers
  // borrow immutable strings only while no ref mutation is possible. The
  // native toolchain builds this file in C++11 mode.
  struct TextLess { bool operator()(const string *a,const string *b) const { return *a < *b; } };
  map<const string*,const string*,TextLess> known;
  // Small/empty legacy lists don't justify building an index.
  bool indexed = in.history.size() + in.saved.size() + in.refFiles.size() + in.downloads.size() >= 16;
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
  for (auto it = in.history.rbegin(); it != in.history.rend(); ++it) {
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
  for (const auto &u : in.saved) {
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
  return changed;
}

inline bool LoadOrMigrate(Fs &fs, const LegacyInputs &legacy, uid::Library &lib,
                          Report &report) {
  report = Report();
  string existing = fs.exists(kLibraryFile) ? fs.read(kLibraryFile) : "";
  // A power cut between removing the primary and renaming the new file leaves
  // no primary but a valid ".old". An empty primary is never a valid library
  // (Serialize always writes a header), so recovering from .old is safe.
  if (existing.empty() && fs.exists(string(kLibraryFile) + ".old")) {
    const string recovered = fs.read(string(kLibraryFile) + ".old");
    if (!recovered.empty()) {
      existing = recovered;
      report.notes += " recovered-old";
    }
  }
  if (!existing.empty()) {
    // Preserve every distinct corrupt version for diagnosis.
    auto preserveCorrupt = [&](const string &text) {
      if (text.empty()) return;
      string corrupt = string(kLibraryFile) + ".corrupt";
      for (int n = 2; fs.exists(corrupt) && fs.read(corrupt) != text && n < 10; ++n)
        corrupt = string(kLibraryFile) + ".corrupt." + std::to_string(n);
      if (!fs.exists(corrupt)) fs.writeAtomic(corrupt, text);
      report.repaired = true;
      if (report.notes.find("corrupt-library") == string::npos)
        report.notes += " corrupt-library";
    };
    uid::Library parsed;
    vector<string> skipped;
    bool parsedOk = uid::ParseLibrary(existing, parsed, &skipped);
    const bool primaryUsable = parsedOk && !(parsed.works.empty() && !skipped.empty());
    if (!primaryUsable && fs.exists(string(kLibraryFile) + ".old")) {
      // Primary exists but is corrupt: prefer a valid backup over rebuilding.
      uid::Library alt;
      vector<string> altSkipped;
      const string backupText = fs.read(string(kLibraryFile) + ".old");
      if (!backupText.empty() && backupText != existing &&
          uid::ParseLibrary(backupText, alt, &altSkipped) &&
          !(alt.works.empty() && !altSkipped.empty())) {
        parsed = alt;
        skipped = altSkipped;
        parsedOk = true;
        preserveCorrupt(existing);
        report.notes += " recovered-old";
      }
    }
    // A truncated/corrupt file with no valid works (only malformed rows) is
    // repaired from legacy instead of being treated as an empty library.
    if (parsedOk && !(parsed.works.empty() && !skipped.empty())) {
      lib = parsed;
      report.versionBefore = parsed.version;
      report.idempotentHit = true;
      // Recovered from .old (missing or corrupt primary): rewrite the primary
      // so the next boot does not have to recover again.
      if (report.notes.find("recovered-old") != string::npos &&
          fs.read(kLibraryFile) != existing) {
        WriteAtomic(fs, kLibraryFile, existing);
      }
      if (!skipped.empty()) {
        string unknown;
        for (const auto &line : skipped) unknown += line + "\n";
        fs.writeAtomic(string(kLibraryFile) + ".unknown", unknown);
        report.notes += " preserved-unknown";
      }
      // Also reconcile new legacy additions and downloads on every boot.
      LegacyInputs in = legacy;
      if (in.history.empty() && fs.exists("history")) in.history = Lines(fs.read("history"));
      if (in.saved.empty() && fs.exists("saved")) in.saved = Lines(fs.read("saved"));
      const bool reconciled = ReconcileLegacy(lib, in, report);
      if (reconciled) {
        if (!WriteAtomic(fs, kLibraryFile, uid::SerializeLibrary(lib)))
          report.notes += " reconcile-write-failed";
      }
      report.works = (int)lib.works.size();
      report.refs = 0; report.history = 0; report.favorites = 0; report.downloads = 0;
      for (const auto &kv : lib.works) {
        report.refs += (int)kv.second.refs.size();
        report.history += (int)kv.second.history.size();
        report.favorites += (int)kv.second.favorites.size();
        report.downloads += (int)kv.second.downloads.size();
      }
      // Legacy files still exist: make sure their backups exist once.
      for (const char *name : {"history", "saved"}) BackupOnce(fs, name, report);
      return true;
    }
    // Corrupt unified file: preserve it for diagnosis and rebuild from legacy.
    preserveCorrupt(existing);
  } else {
    report.versionBefore = 0;
  }
  for (const char *name : {"history", "saved", "feedP", "feedK", "feedR", "feedM",
                           "language", "contentLang", "prefEn", "prefEs", "prefRu",
                           "readerQuality02"})
    BackupOnce(fs, name, report);
  LegacyInputs in = legacy;
  if (in.history.empty() && fs.exists("history")) in.history = Lines(fs.read("history"));
  if (in.saved.empty() && fs.exists("saved")) in.saved = Lines(fs.read("saved"));
  uid::Library built = BuildLibraryFromLegacy(Lang::Es, in, report);
  // Ensure every legacy download has its chapter URL metadata when known.
  for (size_t di = 0; di < in.downloads.size(); ++di) {
    const auto &kv = in.downloads[di];
    if (di < in.downloadChapters.size() && !in.downloadChapters[di].empty())
      for (auto &w : built.works) {
        auto it = std::find(w.second.downloads.begin(), w.second.downloads.end(), kv.first);
        if (it == w.second.downloads.end()) continue;
        const size_t idx = (size_t)(it - w.second.downloads.begin());
        if (w.second.downloadUrls.size() <= idx) w.second.downloadUrls.resize(idx + 1);
        if (w.second.downloadUrls[idx].empty()) w.second.downloadUrls[idx] = in.downloadChapters[di];
      }
  }
  const string text = uid::SerializeLibrary(built);
  uid::Library check;
  if (!uid::ParseLibrary(text, check)) {
    report.notes += " validation-failed";
    return false;
  }
  if (!WriteAtomic(fs, kLibraryFile, text)) {
    report.notes += " write-failed";
    return false;
  }
  lib = built;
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
