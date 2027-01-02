// Manga3DS R08E unified identity model. Pure helpers, no 3DS dependencies.
// Logical work identity is derived from stable provider slugs, never from the
// title alone. Provider references keep the exact URL used by each source.
#pragma once
#include "manga_locale.h"
#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace m3 {
namespace uid {
using std::map;
using std::string;
using std::vector;
using locale::Lang;

enum class Variant {
  Main = 0, Sequel, Prequel, Spinoff, Remake, Special, Novel, Anthology, Unknown
};

inline const char *VariantCode(Variant v) {
  switch (v) {
    case Variant::Main: return "main";
    case Variant::Sequel: return "sequel";
    case Variant::Prequel: return "prequel";
    case Variant::Spinoff: return "spinoff";
    case Variant::Remake: return "remake";
    case Variant::Special: return "special";
    case Variant::Novel: return "novel";
    case Variant::Anthology: return "anthology";
    default: return "unknown";
  }
}
inline Variant VariantFromCode(const string &s) {
  if (s == "main") return Variant::Main;
  if (s == "sequel") return Variant::Sequel;
  if (s == "prequel") return Variant::Prequel;
  if (s == "spinoff") return Variant::Spinoff;
  if (s == "remake") return Variant::Remake;
  if (s == "special") return Variant::Special;
  if (s == "novel") return Variant::Novel;
  if (s == "anthology") return Variant::Anthology;
  return Variant::Unknown;
}

inline string FnvHex(const string &s) {
  uint64_t h = 1469598103934665603ull;
  for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
  static const char hex[] = "0123456789abcdef";
  string out(16, '0');
  for (int i = 15; i >= 0; --i) { out[(size_t)i] = hex[h & 0xf]; h >>= 4; }
  return out;
}

// Stable slug of a series URL. Never uses the display title.
inline string ProviderSlug(const string &url) {
  const char p = providerOf(url);
  const string u = withoutSlash(url);
  if (p == 'R' && starts(u, RSITE + "/titles/")) return remangaSeriesDir(u);
  if (p == 'M' && starts(u, MSITE + "/manga/")) return mangaLibSeriesSlug(u);
  if (p == 'L' && starts(u, L + "/manga/")) {
    auto v = splitPath(u.substr(L.size() + 7));
    if (v.size() == 2) return v[0] + "/" + v[1];
  }
  if (p == 'I' && starts(u, I + "/ver/manga/")) {
    auto v = splitPath(u.substr(I.size() + 11));
    if (v.size() == 2) return v[0];
  }
  if (p == 'K' && starts(u, K + "/manga/")) {
    string s = u.substr(K.size() + 7);
    const size_t dot = s.rfind('.');
    if (dot != string::npos) s.resize(dot);
    return s;
  }
  if (p == 'P' && starts(u, P + "/manga/")) {
    string s = u.substr(P.size() + 7);
    const size_t slash = s.find('/');
    if (slash != string::npos) s.resize(slash);
    return s;
  }
  return "";
}

// Stable per-provider reference id (survives title, cover and host changes
// when the slug is kept).
inline string RefId(char provider, const string &url) {
  const string slug = ProviderSlug(url);
  if (!slug.empty())
    return string("R") + provider + "-" + FnvHex(string(1, provider) + ":" + slug);
  const string clean = withoutSlash(url);
  if (clean.empty()) return "";
  return string("R") + provider + "-" + FnvHex(string(1, provider) + ":u:" + clean);
}

// Deterministic logical id for a set of provider refs.
inline string LogicalId(const vector<string> &refIds, Lang lang) {
  if (refIds.empty()) return "";
  vector<string> v = refIds;
  std::sort(v.begin(), v.end());
  v.erase(std::unique(v.begin(), v.end()), v.end());
  string joined;
  for (const auto &r : v) { if (!joined.empty()) joined += ","; joined += r; }
  return string("W") + locale::Code(lang) + "-" + FnvHex(joined);
}

struct Ref {
  char provider = 0;
  string url;
  string slug;
  string title;
  string cover;
};

struct Work {
  string id;
  Lang lang = Lang::Es;
  string canonicalTitle;
  string normKey;
  Variant variant = Variant::Main;
  vector<Ref> refs;
  vector<string> history;   // provider URLs in read order
  vector<string> favorites; // provider URLs
  vector<string> downloads; // {file, chapterUrl} pairs in downloadsUrl parallel
  vector<string> downloadUrls;
};

struct Library {
  int version = 2;
  map<string, Work> works;
};

inline string EscapeField(const string &s) {
  string o;
  o.reserve(s.size() + 4);
  for (char c : s) {
    if (c == '\\') o += "\\\\";
    else if (c == '\t') o += "\\t";
    else if (c == '\n') o += "\\n";
    else if (c == '\r') o += "\\r";
    else o += c;
  }
  return o;
}

inline vector<string> SplitFields(const string &line) {
  vector<string> out;
  string cur;
  for (size_t i = 0; i < line.size(); ++i) {
    const char c = line[i];
    if (c == '\t') { out.push_back(std::move(cur)); cur.clear(); if(out.size()==7)return out; continue; }
    if (c == '\\' && i + 1 < line.size()) {
      const char n = line[++i];
      if (n == 't') cur += '\t';
      else if (n == 'n') cur += '\n';
      else if (n == 'r') cur += '\r';
      else cur += n;
      continue;
    }
    cur += c;
  }
  out.push_back(std::move(cur));
  return out;
}

inline string SerializeLibrary(const Library &lib) {
  string out = "M3LIB\t2\n";
  for (const auto &kv : lib.works) {
    const Work &w = kv.second;
    out += "W\t" + w.id + "\t" + locale::Code(w.lang) + "\t" +
           EscapeField(w.canonicalTitle) + "\t" + EscapeField(w.normKey) +
           "\t" + VariantCode(w.variant) + "\n";
    for (const auto &r : w.refs)
      out += "R\t" + w.id + "\t" + string(1, r.provider) + "\t" +
             EscapeField(r.url) + "\t" + EscapeField(r.slug) + "\t" +
             EscapeField(r.title) + "\t" + EscapeField(r.cover) + "\n";
    for (const auto &u : w.history) out += "H\t" + w.id + "\t" + EscapeField(u) + "\n";
    for (const auto &u : w.favorites) out += "F\t" + w.id + "\t" + EscapeField(u) + "\n";
    for (size_t i = 0; i < w.downloads.size(); ++i)
      out += "D\t" + w.id + "\t" + EscapeField(w.downloads[i]) + "\t" +
             EscapeField(i < w.downloadUrls.size() ? w.downloadUrls[i] : string()) + "\n";
  }
  return out;
}

inline bool ParseLibrary(const string &text, Library &lib, vector<string> *skipped = nullptr) {
  lib = Library();
  if (skipped) skipped->clear();
  size_t at = 0, skippedBytes=0;
  const auto reject=[&](){lib=Library();if(skipped)skipped->clear();return false;};
  const auto skip=[&](const string&line){if(!skipped)return true;if(skipped->size()>=1024||line.size()>256u*1024u-skippedBytes)return false;skippedBytes+=line.size();skipped->push_back(line);return true;};
  bool header = false;
  int recovered = 0;
  string recoveredLastId;
  auto placeholder = [&](const string &id) -> Work & {
    Work &w = lib.works[id];
    if (w.id.empty()) {
      w.id = id;
      w.lang = Lang::Es;
      w.canonicalTitle = id;
    }
    return w;
  };
  while (at < text.size()) {
    size_t end = text.find('\n', at);
    if (end == string::npos) end = text.size();
    // Refuse the entire abnormal file, rather than allocate unbounded fields
    // or silently return a partially parsed library. Migration preserves it.
    if(end-at>16u*1024u)return reject();
    string line = text.substr(at, end - at);
    at = end + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;
    auto f = SplitFields(line);
    if (!header) {
      if (f.size() < 2 || f[0] != "M3LIB" || f[1] != "2") return reject();
      header = true;
      continue;
    }
    if (f[0] == "W" && f.size() >= 6) {
      Work w;
      w.id = f[1];
      // Recover an empty-id work instead of discarding it and its records.
      if (w.id.empty()) {
        w.id = "Wrecovered-" + FnvHex(line + ":" + std::to_string(recovered++));
        recoveredLastId = w.id;
      } else {
        recoveredLastId.clear();
      }
      w.lang = locale::FromCode(f[2], Lang::Es);
      w.canonicalTitle = f[3];
      w.normKey = f[4];
      w.variant = VariantFromCode(f[5]);
      lib.works[w.id] = w;
    } else if (f[0] == "R" && f.size() >= 6) {
      const string wid = f[1].empty() ? recoveredLastId : f[1];
      if (wid.empty()) { if(!skip(line))return reject(); continue; }
      Work &w = placeholder(wid);
      Ref r;
      r.provider = f[2].empty() ? 0 : f[2][0];
      r.url = f[3];
      r.slug = f[4];
      r.title = f[5];
      if (f.size() > 6) r.cover = f[6];
      if (!r.url.empty()) {
        if (w.refs.empty()) w.lang = locale::ProviderLang(r.provider);
        w.refs.push_back(r);
      }
    } else if (f[0] == "H" && f.size() >= 3) {
      const string wid = f[1].empty() ? recoveredLastId : f[1];
      if (wid.empty()) { if(!skip(line))return reject(); continue; }
      Work &w = placeholder(wid);
      if (std::find(w.history.begin(), w.history.end(), f[2]) == w.history.end())
        w.history.push_back(f[2]);
    } else if (f[0] == "F" && f.size() >= 3) {
      const string wid = f[1].empty() ? recoveredLastId : f[1];
      if (wid.empty()) { if(!skip(line))return reject(); continue; }
      Work &w = placeholder(wid);
      if (std::find(w.favorites.begin(), w.favorites.end(), f[2]) == w.favorites.end())
        w.favorites.push_back(f[2]);
    } else if (f[0] == "D" && f.size() >= 3) {
      const string wid = f[1].empty() ? recoveredLastId : f[1];
      if (wid.empty()) { if(!skip(line))return reject(); continue; }
      Work &w = placeholder(wid);
      if (std::find(w.downloads.begin(), w.downloads.end(), f[2]) == w.downloads.end()) {
        w.downloads.push_back(f[2]);
        w.downloadUrls.push_back(f.size() > 3 ? f[3] : string());
      }
    } else {
      if(!skip(line))return reject();
    }
  }
  return header;
}

inline bool AddRef(Work &w, const Ref &ref) {
  if (ref.url.empty()) return false;
  for (const auto &r : w.refs)
    if (r.provider == ref.provider && r.url == ref.url) return false;
  w.refs.push_back(ref);
  return true;
}

inline string WorkIdForWork(const Work &w) {
  vector<string> ids;
  for (const auto &r : w.refs) ids.push_back(RefId(r.provider, r.url));
  return LogicalId(ids, w.lang);
}

} // namespace uid
} // namespace m3
