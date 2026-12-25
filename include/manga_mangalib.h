// MangaLib API JSON parsing. Pure helpers shared by the 3DS app and host tests.
// Public API only, no authentication and no paywall bypass.
#pragma once
#include "manga_remanga.h"
#include <string>
#include <vector>
#include <algorithm>
#include <cstdlib>
#include <cctype>

namespace m3 {
using namespace std;

inline bool mangaLibValidSlug(const string &s) {
  if (s.empty() || s.size() > 160) return false;
  for (char c : s) {
    if (!(isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '%')) return false;
  }
  return true;
}
inline bool mangaLibValidToken(const string &s, size_t maxLen) {
  if (s.empty() || s.size() > maxLen) return false;
  for (char c : s) {
    if (!(isdigit((unsigned char)c) || c == '.' || c == '_' || c == '-')) return false;
  }
  return true;
}
inline string mangaLibSafeCover(const string &raw) {
  string u = raw;
  if (u.empty() || u.size() > 2048 || u.find_first_of(" \t\r\n") != string::npos) return "";
  if (starts(u, "//")) u = "https:" + u;
  if (!starts(u, "https://")) return "";
  return mangaLibImageHost(u) || starts(u, MCOVER) || starts(u, MAPI) || starts(u, "https://cover.cdnlibs.org")
             ? u : "";
}
inline string mangaLibCoverFrom(const string &json, size_t obj) {
  size_t vs = 0, ve = 0;
  if (!rjFindField(json, obj, "cover", vs, ve) || vs >= json.size() || json[vs] != '{') return "";
  for (const char *k : {"default", "md", "thumbnail"}) {
    string u = mangaLibSafeCover(rjStringField(json, vs, k));
    if (!u.empty()) return u;
  }
  return "";
}
inline string mangaLibSlugFrom(const string &json, size_t obj) {
  string slug = rjStringField(json, obj, "slug");
  if (mangaLibValidSlug(slug)) return slug;
  string slugUrl = rjStringField(json, obj, "slug_url");
  size_t at = slugUrl.find("--");
  if (at != string::npos) {
    string tail = slugUrl.substr(at + 2);
    if (mangaLibValidSlug(tail)) return tail;
  }
  return "";
}
struct MangaLibCard { string url, cover, title, altTitle, year; };
inline bool mangaLibParseCards(const string &json, vector<MangaLibCard> &out) {
  out.clear();
  size_t begin = 0, end = 0;
  if (!rjArrayRange(json, 0, "data", begin, end)) return false;
  vector<pair<size_t, size_t>> objs;
  rjObjectsInRange(json, begin, end, objs);
  for (const auto &o : objs) {
    string slug = mangaLibSlugFrom(json, o.first);
    if (slug.empty()) continue;
    MangaLibCard card;
    card.url = mangaLibSeriesUrl(slug);
    card.cover = mangaLibCoverFrom(json, o.first);
    card.title = rjStringField(json, o.first, "rus_name");
    card.altTitle = rjStringField(json, o.first, "name");
    if (card.title.empty()) card.title = card.altTitle;
    if (card.title.empty()) card.altTitle.clear();
    long long yr = 0;
    if (rjIntValue(json, o.first, "year", yr) && yr > 1900 && yr < 2200)
      card.year = to_string(yr);
    else {
      string rd = rjStringField(json, o.first, "releaseDate");
      if (rd.size() >= 4 && rd.find_first_not_of("0123456789", 0) != 0) card.year = rd.substr(0, 4);
    }
    if (find_if(out.begin(), out.end(), [&](const MangaLibCard &c) { return c.url == card.url; }) != out.end())
      continue;
    out.push_back(card);
  }
  return true;
}
struct MangaLibTitleInfo {
  string slug, name, cover, description;
};
inline bool mangaLibParseTitle(const string &json, MangaLibTitleInfo &out) {
  out = MangaLibTitleInfo();
  size_t vs = 0, ve = 0;
  if (!rjFindField(json, 0, "data", vs, ve) || vs >= json.size() || json[vs] != '{') return false;
  out.slug = mangaLibSlugFrom(json, vs);
  out.name = rjStringField(json, vs, "rus_name");
  if (out.name.empty()) out.name = rjStringField(json, vs, "name");
  out.cover = mangaLibCoverFrom(json, vs);
  string desc = rjStringField(json, vs, "summary");
  if (desc.empty()) desc = rjStringField(json, vs, "description");
  out.description = remangaCleanText(desc);
  return !out.slug.empty() || !out.name.empty() || !out.cover.empty() || !out.description.empty();
}
struct MangaLibChapter {
  string url, number, volume;
  long long id = 0;
};
inline bool mangaLibChapterLockedAt(const string &json, size_t obj) {
  bool paid = rjBoolField(json, obj, "is_paid", false);
  if (!paid) paid = rjBoolField(json, obj, "is_premium", false) || rjBoolField(json, obj, "paid", false);
  bool bought = rjBoolField(json, obj, "is_bought", false);
  if (!bought) bought = rjBoolField(json, obj, "is_available", false);
  return paid && !bought;
}
inline bool mangaLibParseChapters(const string &json, const string &slug,
                                  vector<MangaLibChapter> &out, bool &hasNext) {
  out.clear();
  hasNext = false;
  if (slug.empty() || !mangaLibValidSlug(slug)) return false;
  size_t begin = 0, end = 0;
  if (!rjArrayRange(json, 0, "data", begin, end)) return false;
  vector<pair<size_t, size_t>> objs;
  rjObjectsInRange(json, begin, end, objs);
  for (const auto &o : objs) {
    if (mangaLibChapterLockedAt(json, o.first)) continue;
    string volume = rjStringField(json, o.first, "volume");
    string number = rjStringField(json, o.first, "number");
    if (number.empty()) number = rjStringField(json, o.first, "number_secondary");
    if (volume.empty()) {
      // Some titles list volume 0 as an empty string. The API still needs a value.
      volume = "0";
    }
    if (volume == "null") volume = "0";
    if (number == "null") number.clear();
    if (!mangaLibValidToken(volume, 12) || !mangaLibValidToken(number, 24)) continue;
    MangaLibChapter ch;
    long long id = 0;
    rjIntValue(json, o.first, "id", id);
    if (id <= 0) continue;
    ch.id = id;
    ch.volume = volume;
    ch.number = number;
    ch.url = mangaLibChapterUrl(slug, volume, number);
    if (find_if(out.begin(), out.end(), [&](const MangaLibChapter &c) { return c.url == ch.url; }) != out.end())
      continue;
    out.push_back(ch);
  }
  size_t mvs = 0, mve = 0;
  if (rjFindField(json, 0, "meta", mvs, mve) && mvs < json.size() && json[mvs] == '{') {
    size_t vs = 0, ve = 0;
    if (rjFindField(json, mvs, "has_next_page", vs, ve)) {
      string raw = rjTrimRaw(json, vs, ve);
      hasNext = raw == "true" || raw == "1" || raw == "\"1\"";
    }
  }
  return true;
}
inline bool mangaLibChapterLess(const MangaLibChapter &a, const MangaLibChapter &b) {
  char *ea = nullptr, *eb = nullptr;
  double na = strtod(a.number.c_str(), &ea), nb = strtod(b.number.c_str(), &eb);
  bool va = ea && *ea == 0 && ea != a.number.c_str();
  bool vb = eb && *eb == 0 && eb != b.number.c_str();
  if (va && vb && na != nb) return na < nb;
  if (va != vb) return va;
  if (a.number != b.number) return a.number < b.number;
  char *eva = nullptr, *evb = nullptr;
  double vola = strtod(a.volume.c_str(), &eva), volb = strtod(b.volume.c_str(), &evb);
  if (vola != volb) return vola < volb;
  return a.id < b.id;
}
inline bool mangaLibChapterLocked(const string &json, long long &chapterId) {
  chapterId = 0;
  size_t vs = 0, ve = 0;
  if (!rjFindField(json, 0, "data", vs, ve) || vs >= json.size() || json[vs] != '{') return false;
  rjIntValue(json, vs, "id", chapterId);
  return mangaLibChapterLockedAt(json, vs);
}
inline long long mangaLibChapterIdFromJson(const string &json) {
  long long id = 0;
  size_t vs = 0, ve = 0;
  if (!rjFindField(json, 0, "data", vs, ve) || vs >= json.size() || json[vs] != '{') return 0;
  rjIntValue(json, vs, "id", id);
  return id;
}
inline string mangaLibPageUrl(const string &raw, const string &slug, const string &cid, const string &image) {
  string u = raw;
  if (!u.empty()) {
    if (u.size() > 2048 || u.find_first_of(" \t\r\n") != string::npos) return "";
    if (starts(u, "https://")) return u;
    if (starts(u, "//")) {
      string tail = u.substr(2);
      if (starts(tail, "manga/")) return string(MIMG) + "/" + tail;
      return "https:" + u;
    }
    while (!u.empty() && u[0] == '/') u.erase(0, 1);
    if (u.empty()) return "";
    return string(MIMG) + "/" + u;
  }
  if (image.empty() || image.size() > 200 || image.find_first_of(" \t\r\n/") != string::npos) return "";
  if (cid.empty() || slug.empty()) return "";
  return string(MIMG) + "/manga/" + slug + "/chapters/" + cid + "/" + image;
}
inline bool mangaLibParsePages(const string &json, const string &slug, vector<string> &out) {
  out.clear();
  size_t ds = 0, de = 0;
  if (!rjFindField(json, 0, "data", ds, de) || ds >= json.size() || json[ds] != '{') return false;
  if (mangaLibChapterLockedAt(json, ds)) return false;
  string cid = rjRawField(json, ds, "id");
  if (cid == "null") cid.clear();
  size_t begin = 0, end = 0;
  if (!rjArrayRange(json, ds, "pages", begin, end)) return false;
  vector<pair<size_t, size_t>> objs;
  rjObjectsInRange(json, begin, end, objs);
  struct Row { long long order; int seq; string url; };
  vector<Row> rows;
  int seq = 0;
  for (const auto &o : objs) {
    string raw = rjStringField(json, o.first, "url");
    string image = rjStringField(json, o.first, "image");
    string url = mangaLibPageUrl(raw, slug, cid, image);
    if (url.empty()) continue;
    long long order = seq;
    rjIntValue(json, o.first, "slug", order);
    rows.push_back({order, seq++, url});
  }
  sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
    if (a.order != b.order) return a.order < b.order;
    return a.seq < b.seq;
  });
  for (const auto &r : rows)
    if (find(out.begin(), out.end(), r.url) == out.end()) out.push_back(r.url);
  return !out.empty();
}
} // namespace m3
