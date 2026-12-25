// ReManga API v2 parsing. Pure helpers shared by the 3DS app and host tests.
// No auth, no paid-content bypass: only public endpoints and free chapters.
#pragma once
#include "manga_parse.h"
#include <string>
#include <vector>
#include <algorithm>
#include <cstdlib>
#include <cctype>

namespace m3 {
using namespace std;

inline void rjSkipWs(const string &s, size_t &p) {
  while (p < s.size() && (unsigned char)s[p] <= 32) ++p;
}
inline void rjSkipString(const string &s, size_t &p) {
  if (p >= s.size() || s[p] != '"') return;
  ++p;
  while (p < s.size()) {
    char c = s[p++];
    if (c == '\\' && p < s.size()) {
      if (s[p] == 'u' && p + 4 < s.size()) p += 5;
      else ++p;
    } else if (c == '"') break;
  }
}
inline void rjSkipValue(const string &s, size_t &p) {
  rjSkipWs(s, p);
  if (p >= s.size()) return;
  char c = s[p];
  if (c == '"') { rjSkipString(s, p); return; }
  if (c == '{' || c == '[') {
    char open = c, close = c == '{' ? '}' : ']';
    int depth = 1;
    ++p;
    while (p < s.size() && depth) {
      char d = s[p];
      if (d == '"') { rjSkipString(s, p); continue; }
      if (d == open) ++depth;
      else if (d == close) --depth;
      ++p;
    }
    return;
  }
  while (p < s.size() && s[p] != ',' && s[p] != '}' && s[p] != ']' && (unsigned char)s[p] > 32) ++p;
}
inline unsigned rjHex4(const string &s, size_t p) {
  unsigned v = 0;
  for (size_t i = 0; i < 4 && p + i < s.size(); ++i) {
    char c = s[p + i];
    v <<= 4;
    if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
    else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
    else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
  }
  return v;
}
inline void rjAppendUtf8(string &out, unsigned cp) {
  if (cp <= 0x7F) out += (char)cp;
  else if (cp <= 0x7FF) {
    out += (char)(0xC0 | (cp >> 6));
    out += (char)(0x80 | (cp & 0x3F));
  } else if (cp <= 0xFFFF) {
    out += (char)(0xE0 | (cp >> 12));
    out += (char)(0x80 | ((cp >> 6) & 0x3F));
    out += (char)(0x80 | (cp & 0x3F));
  } else {
    out += (char)(0xF0 | (cp >> 18));
    out += (char)(0x80 | ((cp >> 12) & 0x3F));
    out += (char)(0x80 | ((cp >> 6) & 0x3F));
    out += (char)(0x80 | (cp & 0x3F));
  }
}
// Reads a JSON string at p (p must point to the opening quote).
inline bool rjReadString(const string &s, size_t &p, string &out) {
  out.clear();
  size_t q = p;
  rjSkipWs(s, q);
  if (q >= s.size() || s[q] != '"') return false;
  ++q;
  while (q < s.size()) {
    char c = s[q++];
    if (c == '"') { p = q; return true; }
    if (c != '\\') { out += c; continue; }
    if (q >= s.size()) break;
    char e = s[q++];
    if (e == '"' || e == '\\' || e == '/') out += e;
    else if (e == 'b') out += '\b';
    else if (e == 'f') out += '\f';
    else if (e == 'n') out += '\n';
    else if (e == 'r') out += '\r';
    else if (e == 't') out += '\t';
    else if (e == 'u' && q + 4 <= s.size()) {
      unsigned cp = rjHex4(s, q);
      q += 4;
      if (cp >= 0xD800 && cp <= 0xDBFF && q + 6 <= s.size() && s[q] == '\\' && s[q + 1] == 'u') {
        unsigned lo = rjHex4(s, q + 2);
        if (lo >= 0xDC00 && lo <= 0xDFFF) {
          cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
          q += 6;
        }
      }
      rjAppendUtf8(out, cp);
    }
  }
  return false;
}
// Finds a direct field of the JSON object at objStart (points to '{').
inline bool rjFindField(const string &s, size_t objStart, const string &key,
                        size_t &valStart, size_t &valEnd) {
  size_t p = objStart;
  rjSkipWs(s, p);
  if (p >= s.size() || s[p] != '{') return false;
  ++p;
  while (p < s.size()) {
    rjSkipWs(s, p);
    if (p >= s.size() || s[p] == '}') return false;
    if (s[p] != '"') return false;
    string k;
    if (!rjReadString(s, p, k)) return false;
    rjSkipWs(s, p);
    if (p >= s.size() || s[p] != ':') return false;
    ++p;
    rjSkipWs(s, p);
    size_t vs = p;
    rjSkipValue(s, p);
    size_t ve = p;
    if (k == key) { valStart = vs; valEnd = ve; return true; }
    rjSkipWs(s, p);
    if (p < s.size() && s[p] == ',') { ++p; continue; }
    if (p < s.size() && s[p] == '}') return false;
    return false;
  }
  return false;
}
inline string rjTrimRaw(const string &s, size_t a, size_t b) {
  while (a < b && (unsigned char)s[a] <= 32) ++a;
  while (b > a && (unsigned char)s[b - 1] <= 32) --b;
  return s.substr(a, b - a);
}
inline string rjStringField(const string &s, size_t obj, const char *key) {
  size_t vs = 0, ve = 0;
  if (!rjFindField(s, obj, key, vs, ve) || vs >= s.size() || s[vs] != '"') return "";
  string out;
  size_t p = vs;
  if (!rjReadString(s, p, out)) return "";
  return out;
}
inline string rjRawField(const string &s, size_t obj, const char *key) {
  size_t vs = 0, ve = 0;
  if (!rjFindField(s, obj, key, vs, ve)) return "";
  return rjTrimRaw(s, vs, ve);
}
inline bool rjIntValue(const string &s, size_t obj, const char *key, long long &out) {
  string v = rjRawField(s, obj, key);
  if (v.empty() || v == "null") return false;
  if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
  if (v.empty()) return false;
  char *end = nullptr;
  out = strtoll(v.c_str(), &end, 10);
  return end && *end == 0;
}
inline bool rjBoolField(const string &s, size_t obj, const char *key, bool fallback = false) {
  string v = rjRawField(s, obj, key);
  if (v == "true") return true;
  if (v == "false") return false;
  return fallback;
}
// Collects every JSON object inside [begin,end), including objects nested in arrays.
inline void rjObjectsInRange(const string &s, size_t begin, size_t end,
                             vector<pair<size_t, size_t>> &out) {
  size_t p = begin;
  while (p < end && p < s.size()) {
    char c = s[p];
    if (c == '"') { rjSkipString(s, p); continue; }
    if (c == '{') {
      size_t st = p;
      rjSkipValue(s, p);
      if (p > end) p = end;
      out.push_back(make_pair(st, p));
      continue;
    }
    ++p;
  }
}
inline bool rjArrayRange(const string &s, size_t obj, const char *key,
                         size_t &begin, size_t &end) {
  size_t vs = 0, ve = 0;
  if (!rjFindField(s, obj, key, vs, ve) || vs >= s.size() || s[vs] != '[') return false;
  begin = vs;
  end = ve;
  return true;
}
inline string remangaDecodeEntities(const string &in) {
  string out;
  for (size_t i = 0; i < in.size(); ++i) {
    if (in[i] != '&') { out += in[i]; continue; }
    size_t semi = in.find(';', i + 1);
    if (semi == string::npos || semi - i > 10) { out += in[i]; continue; }
    string e = in.substr(i + 1, semi - i - 1);
    if (e == "amp") out += '&';
    else if (e == "quot") out += '"';
    else if (e == "apos" || e == "#039" || e == "#39") out += '\'';
    else if (e == "lt") out += '<';
    else if (e == "gt") out += '>';
    else if (e == "nbsp") out += ' ';
    else { out += in.substr(i, semi - i + 1); }
    i = semi;
  }
  return out;
}
inline string remangaCleanText(const string &html) {
  string text;
  bool tag = false;
  for (size_t i = 0; i < html.size(); ++i) {
    char c = html[i];
    if (c == '<') { tag = true; if (!text.empty() && text.back() != ' ' && text.back() != '\n') text += ' '; continue; }
    if (tag) { if (c == '>') tag = false; continue; }
    text += c;
  }
  text = remangaDecodeEntities(text);
  string out;
  bool space = false;
  for (size_t i = 0; i < text.size(); ++i) {
    unsigned char c = (unsigned char)text[i];
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { space = !out.empty(); continue; }
    if (space) { out += ' '; space = false; }
    out += (char)c;
  }
  // Keep a bounded UTF-8 prefix for the info panel (600 bytes).
  if (out.size() > 600) {
    size_t cut = 600;
    while (cut > 0 && ((unsigned char)out[cut] & 0xC0) == 0x80) --cut;
    out.resize(cut);
  }
  return out;
}
inline string remangaAbsoluteImage(const string &link, const string &server) {
  string u = link;
  if (u.empty() || u.size() > 2048 || u.find_first_of(" \t\r\n") != string::npos) return "";
  if (starts(u, "//")) u = "https:" + u;
  else if (starts(u, "/")) {
    if (starts(server, "https://")) {
      size_t e = server.find('/', 8);
      u = (e == string::npos ? server : server.substr(0, e)) + u;
    } else u = string(RSITE) + u;
  } else if (!starts(u, "https://")) {
    if (!server.empty()) u = server + u;
    else u = string(RSITE) + "/" + u;
  }
  if (!starts(u, "https://")) return "";
  return u;
}
inline string remangaCoverValue(const string &s, size_t obj) {
  size_t vs = 0, ve = 0;
  if (!rjFindField(s, obj, "cover", vs, ve) && !rjFindField(s, obj, "img", vs, ve)) return "";
  if (vs >= s.size() || s[vs] != '{') return "";
  for (const char *k : {"high", "mid", "low"}) {
    string link = rjStringField(s, vs, k);
    string u = remangaAbsoluteImage(link, "");
    if (!u.empty()) return u;
  }
  return "";
}
struct RemangaCard { string url, cover, title, altTitle, year; };
inline bool remangaParseCards(const string &json, vector<RemangaCard> &out) {
  out.clear();
  size_t begin = 0, end = 0;
  if (!rjArrayRange(json, 0, "results", begin, end)) return false;
  vector<pair<size_t, size_t>> objs;
  rjObjectsInRange(json, begin, end, objs);
  for (const auto &o : objs) {
    string dir = rjStringField(json, o.first, "dir");
    if (dir.empty() || dir.size() > 160) continue;
    bool ok = true;
    for (char c : dir) if (!(isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '%' || c == '<' || c == '>')) { ok = false; break; }
    if (!ok) continue;
    RemangaCard card;
    card.url = remangaSeriesUrl(dir);
    card.cover = remangaCoverValue(json, o.first);
    card.title = rjStringField(json, o.first, "main_name");
    card.altTitle = rjStringField(json, o.first, "secondary_name");
    if (card.title.empty()) card.title = card.altTitle;
    if (card.title.empty()) card.title = rjStringField(json, o.first, "name");
    if (card.title.empty()) card.altTitle.clear();
    long long yr = 0;
    if (rjIntValue(json, o.first, "issue_year", yr) && yr > 1900 && yr < 2200)
      card.year = to_string(yr);
    else {
      string s = rjStringField(json, o.first, "issue_year");
      if (s.size() == 4 && s.find_first_not_of("0123456789") == string::npos) card.year = s;
    }
    out.push_back(card);
  }
  return true;
}
struct RemangaTitleInfo {
  string dir, description, cover;
  long long branchId = 0;
  int branchCount = 0;
};
inline bool remangaParseTitle(const string &json, RemangaTitleInfo &out) {
  out = RemangaTitleInfo();
  out.dir = rjStringField(json, 0, "dir");
  out.description = remangaCleanText(rjStringField(json, 0, "description"));
  out.cover = remangaCoverValue(json, 0);
  size_t begin = 0, end = 0;
  if (rjArrayRange(json, 0, "branches", begin, end)) {
    vector<pair<size_t, size_t>> objs;
    rjObjectsInRange(json, begin, end, objs);
    long long bestId = 0, bestCount = -1;
    for (const auto &o : objs) {
      long long id = 0, count = 0;
      if (!rjIntValue(json, o.first, "id", id) || id <= 0) continue;
      if (!rjIntValue(json, o.first, "count_chapters", count)) count = 0;
      ++out.branchCount;
      if (count > bestCount) { bestCount = count; bestId = id; }
    }
    out.branchId = bestId;
  }
  return !out.dir.empty() || out.branchId > 0 || !out.cover.empty() || !out.description.empty();
}
struct RemangaChapter {
  string url, number;
  long long id = 0;
};
inline string remangaSafeNumber(const string &raw, const string &fallback) {
  string n;
  for (char c : raw) {
    if (isalnum((unsigned char)c) || c == '.' || c == '-' || c == '_') n += c;
  }
  if (n.empty() || n.size() > 24 || n == "-" || n == ".") return fallback;
  return n;
}
inline bool remangaParseChapters(const string &json, const string &dir,
                                 vector<RemangaChapter> &out, bool &hasNext) {
  out.clear();
  hasNext = false;
  size_t begin = 0, end = 0;
  if (!rjArrayRange(json, 0, "results", begin, end)) return false;
  vector<pair<size_t, size_t>> objs;
  rjObjectsInRange(json, begin, end, objs);
  for (const auto &o : objs) {
    long long id = 0;
    if (!rjIntValue(json, o.first, "id", id) || id <= 0) continue;
    bool paid = rjBoolField(json, o.first, "is_paid", false);
    bool bought = rjBoolField(json, o.first, "is_bought", false);
    if (paid && !bought) continue; // locked paid chapter; never bypass paywall
    string raw = rjStringField(json, o.first, "chapter");
    if (raw.empty()) raw = rjStringField(json, o.first, "name");
    string number = remangaSafeNumber(raw, to_string(id));
    RemangaChapter ch;
    ch.id = id;
    ch.number = number;
    ch.url = remangaChapterUrl(dir, number, to_string(id));
    out.push_back(ch);
  }
  string next = rjRawField(json, 0, "next");
  if (!next.empty() && next != "null" && next != "false" && next != "\"\"" && next != "0") {
    if (next.size() >= 2 && next.front() == '"' && next.back() == '"') next = next.substr(1, next.size() - 2);
    char *ep = nullptr;
    long long v = strtoll(next.c_str(), &ep, 10);
    if (ep && *ep == 0) hasNext = v > 0;
    else hasNext = !next.empty();
  }
  return true;
}
inline bool remangaChapterLocked(const string &json, long long &chapterId) {
  chapterId = 0;
  rjIntValue(json, 0, "id", chapterId);
  bool paid = rjBoolField(json, 0, "is_paid", false);
  bool bought = rjBoolField(json, 0, "is_bought", false);
  return paid && !bought;
}
inline long long remangaChapterIdFromJson(const string &json) {
  long long id = 0;
  rjIntValue(json, 0, "id", id);
  return id;
}
inline string remangaServerBase(const string &json) {
  size_t vs = 0, ve = 0;
  if (!rjFindField(json, 0, "server", vs, ve) || vs >= json.size() || json[vs] != '{') return string(RSITE);
  string link = rjStringField(json, vs, "link");
  if (link.empty()) link = rjStringField(json, vs, "fallback_link");
  if (link.empty() || !starts(link, "https://")) return string(RSITE);
  if (link.back() != '/') link += '/';
  return link;
}
inline bool remangaParsePages(const string &json, vector<string> &out) {
  out.clear();
  long long cid = 0;
  if (remangaChapterLocked(json, cid)) return false;
  size_t begin = 0, end = 0;
  if (!rjArrayRange(json, 0, "pages", begin, end)) return false;
  const string server = remangaServerBase(json);
  vector<pair<size_t, size_t>> objs;
  rjObjectsInRange(json, begin, end, objs);
  struct Row { long long id; int seq; string url; };
  vector<Row> rows;
  int seq = 0;
  for (const auto &o : objs) {
    string link = rjStringField(json, o.first, "link");
    if (link.empty()) continue;
    string abs = remangaAbsoluteImage(link, server);
    if (abs.empty()) continue;
    long long id = 0;
    if (!rjIntValue(json, o.first, "id", id)) id = seq;
    rows.push_back({id, seq++, abs});
  }
  sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
    if (a.id != b.id) return a.id < b.id;
    return a.seq < b.seq;
  });
  for (const auto &r : rows) if (find(out.begin(), out.end(), r.url) == out.end()) out.push_back(r.url);
  return !out.empty();
}
inline bool remangaChapterLess(const RemangaChapter &a, const RemangaChapter &b) {
  char *ea = nullptr, *eb = nullptr;
  double da = strtod(a.number.c_str(), &ea);
  double db = strtod(b.number.c_str(), &eb);
  bool na = ea && *ea == 0 && ea != a.number.c_str();
  bool nb = eb && *eb == 0 && eb != b.number.c_str();
  if (na && nb && da != db) return da < db;
  if (na != nb) return na;
  if (a.number != b.number) return a.number < b.number;
  return a.id < b.id;
}
// Selects the branch with the largest chapter count (stable on ties).
inline long long remangaNextPage(const string &json) {
  string next = rjRawField(json, 0, "next");
  if (next.empty() || next == "null" || next == "false" || next == "\"\"" || next == "0") return 0;
  if (next.size() >= 2 && next.front() == '"' && next.back() == '"') next = next.substr(1, next.size() - 2);
  char *ep = nullptr;
  long long v = strtoll(next.c_str(), &ep, 10);
  if (ep && *ep == 0) return v > 0 ? v : 0;
  return next.empty() ? 0 : 1;
}
} // namespace m3
