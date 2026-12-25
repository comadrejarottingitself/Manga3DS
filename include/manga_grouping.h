// Manga3DS R08E conservative work identification and grouping.
// Pure UTF-8 normalization for Spanish, English and Russian titles.
// Priority: never group ambiguous works (avoid false positives).
#pragma once
#include "manga_unified.h"
#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace m3 {
namespace grp {
using std::map;
using std::string;
using std::vector;
using locale::Lang;
using uid::Variant;

inline void AppendUtf8(string &out, unsigned cp) {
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

inline unsigned DecodeUtf8(const string &s, size_t &i) {
  const unsigned char c = (unsigned char)s[i];
  if (c < 0x80) { ++i; return c; }
  unsigned cp = 0;
  int extra = 0;
  if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
  else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
  else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
  else { ++i; return '?'; }
  if (i + (size_t)extra >= s.size()) { ++i; return '?'; }
  for (int k = 1; k <= extra; ++k) {
    const unsigned char d = (unsigned char)s[i + (size_t)k];
    if ((d & 0xC0) != 0x80) { ++i; return '?'; }
    cp = (cp << 6) | (d & 0x3F);
  }
  i += (size_t)extra + 1;
  return cp;
}

// Case fold + remove accents for Latin and Cyrillic. Returns 0 for marks and
// punctuation (they become word separators).
inline unsigned FoldCp(unsigned cp) {
  if (cp >= 0x300 && cp <= 0x36F) return 0; // combining marks
  if (cp >= 'A' && cp <= 'Z') return cp + 32;
  if (cp >= '0' && cp <= '9') return cp;
  if (cp >= 'a' && cp <= 'z') return cp;
  if (cp >= 0xC0 && cp <= 0xFF) {
    if (cp == 0xC6) return 'a'; // Æ
    if (cp == 0xD7) return 0;   // ×
    if (cp == 0xDE) return 't'; // Þ
    if (cp == 0xDF) return 's'; // ß
    if (cp == 0xF7) return 0;   // ÷
    if (cp >= 0xC0 && cp <= 0xC5) return 'a';
    if (cp == 0xC7) return 'c';
    if (cp >= 0xC8 && cp <= 0xCB) return 'e';
    if (cp >= 0xCC && cp <= 0xCF) return 'i';
    if (cp == 0xD0) return 'd';
    if (cp == 0xD1) return 'n';
    if (cp >= 0xD2 && cp <= 0xD6) return 'o';
    if (cp >= 0xD8 && cp <= 0xDC) return 'u';
    if (cp == 0xDD) return 'y';
    if (cp >= 0xE0 && cp <= 0xE5) return 'a';
    if (cp == 0xE7) return 'c';
    if (cp >= 0xE8 && cp <= 0xEB) return 'e';
    if (cp >= 0xEC && cp <= 0xEF) return 'i';
    if (cp == 0xF0) return 'd';
    if (cp == 0xF1) return 'n';
    if (cp >= 0xF2 && cp <= 0xF6) return 'o';
    if (cp >= 0xF8 && cp <= 0xFC) return 'u';
    if (cp == 0xFD || cp == 0xFF) return 'y';
  }
  if (cp == 0x152 || cp == 0x153) return 'o'; // Œ œ
  if (cp == 0x178) return 'y';               // Ÿ
  if (cp >= 0x410 && cp <= 0x42F) return (cp - 0x410) + 0x430; // А-Я
  if (cp == 0x401) return 0x435; // Ё -> е
  if (cp == 0x451) return 0x435; // ё -> е
  if (cp >= 0x430 && cp <= 0x44F) return cp;
  // Ukrainian/Belarusian letters folded to closest Russian common letters so
  // the same work typed from different keyboards still matches.
  if (cp == 0x490 || cp == 0x491) return 0x433; // Ґ ґ -> г
  if (cp == 0x404 || cp == 0x454) return 0x454; // Є є -> е (uppercase below)
  if (cp == 0x404) return 0x435;
  if (cp == 0x406 || cp == 0x456) return 0x456; // І і -> и handled below
  if (cp == 0x406) return 0x438;
  if (cp == 0x407 || cp == 0x457) return 0x457; // Ї ї -> и
  if (cp == 0x407) return 0x438;
  if (cp == 0x418 || cp == 0x439) return cp; // И Й normal
  if (cp >= 0x4D0 && cp <= 0x52F) return cp; // other Cyrillic kept
  return cp;
}

inline unsigned FoldFinal(unsigned cp) {
  if (cp == 0x454) return 0x435; // є -> е
  if (cp == 0x456) return 0x438; // і -> и
  if (cp == 0x457) return 0x438; // ї -> и
  return cp;
}

inline bool IsWordCp(unsigned cp) {
  if ((cp >= 'a' && cp <= 'z') || (cp >= '0' && cp <= '9')) return true;
  // Latin-1 letters (exclude punctuation like ¡ ¿ « » · × ÷).
  if (cp >= 0xC0 && cp <= 0xFF) return cp != 0xD7 && cp != 0xF7;
  // Cyrillic and extended Cyrillic.
  if (cp >= 0x400 && cp <= 0x52F) return true;
  // Other scripts (CJK, kana, hangul) are words; punctuation/space are not.
  if (cp >= 0x3000 && cp <= 0x9FFF) return true;
  if (cp >= 0xAC00 && cp <= 0xD7AF) return true;
  return false;
}

inline string Normalize(const string &input) {
  string out;
  out.reserve(input.size());
  size_t i = 0;
  bool space = false;
  while (i < input.size()) {
    unsigned cp = DecodeUtf8(input, i);
    if (cp >= 0x300 && cp <= 0x36F) continue;
    cp = FoldFinal(FoldCp(cp));
    if (!IsWordCp(cp)) {
      if (!out.empty()) space = true;
      continue;
    }
    if (space) { out += ' '; space = false; }
    AppendUtf8(out, cp);
  }
  return out;
}

inline vector<string> Tokens(const string &norm) {
  vector<string> v;
  size_t i = 0;
  while (i < norm.size()) {
    while (i < norm.size() && norm[i] == ' ') ++i;
    size_t j = i;
    while (j < norm.size() && norm[j] != ' ') ++j;
    if (j > i) v.push_back(norm.substr(i, j - i));
    i = j;
  }
  return v;
}

inline bool HasToken(const vector<string> &t, const char *w) {
  for (const auto &x : t) if (x == w) return true;
  return false;
}

// Conservative variant classification. Used to keep sequels, prequels,
// spin-offs, remakes, specials and novels out of the same group.
inline Variant DetectVariant(const string &norm) {
  const vector<string> t = Tokens(norm);
  if (HasToken(t, "novela") || HasToken(t, "novel") || HasToken(t, "ранобэ") ||
      HasToken(t, "ранобэ") || HasToken(t, "новелла") || HasToken(t, "ln"))
    return Variant::Novel;
  if (HasToken(t, "spin") || HasToken(t, "spinoff") || HasToken(t, "gaiden") ||
      HasToken(t, "спинофф") || HasToken(t, "гайден"))
    return Variant::Spinoff;
  if (HasToken(t, "prequel") || HasToken(t, "precuela") || HasToken(t, "приквел"))
    return Variant::Prequel;
  if (HasToken(t, "sequel") || HasToken(t, "secuela") || HasToken(t, "сиквел") ||
      HasToken(t, "continuacion") || HasToken(t, "продолжение"))
    return Variant::Sequel;
  if (HasToken(t, "remake") || HasToken(t, "reinterpretacion") ||
      HasToken(t, "ремейк"))
    return Variant::Remake;
  if (HasToken(t, "special") || HasToken(t, "especial") || HasToken(t, "ova") ||
      HasToken(t, "oneshot") || HasToken(t, "one-shot") || HasToken(t, "спешл"))
    return Variant::Special;
  if (HasToken(t, "anthology") || HasToken(t, "antologia") ||
      HasToken(t, "антология"))
    return Variant::Anthology;
  // "Season 2", "Part 2", "2nd season" mark a continuation, not the main work.
  for (size_t i = 0; i + 1 < t.size(); ++i) {
    const bool word = t[i] == "season" || t[i] == "temporada" ||
                      t[i] == "parte" || t[i] == "part" ||
                      t[i] == "сезон" || t[i] == "часть";
    const bool num = t[i + 1].size() <= 2 && !t[i + 1].empty() &&
                     t[i + 1].find_first_not_of("0123456789") == string::npos;
    if (word && num) return Variant::Sequel;
    const bool word2 = t[i + 1] == "season" || t[i + 1] == "temporada" ||
                       t[i + 1] == "parte" || t[i + 1] == "part" ||
                       t[i + 1] == "сезон" || t[i + 1] == "часть";
    const bool num1 = t[i].size() <= 2 && !t[i].empty() &&
                      t[i].find_first_not_of("0123456789") == string::npos;
    if (num1 && word2) return Variant::Sequel;
  }
  for (const auto &x : t)
    if (x == "ii" || x == "iii" || x == "iv" || x == "2nd" || x == "3rd")
      return Variant::Sequel;
  return Variant::Main;
}

struct Meta {
  string title, altTitle, author, artist, year, format, status, externalId;
};

struct Match {
  enum Tier { None = 0, Exact = 1, Strong = 2 } tier = None;
  string reason;
};

inline bool NonEmptyEqual(const string &a, const string &b) {
  if (a.empty() || b.empty()) return false;
  return a == b;
}

// Only exact normalized matches (primary or known alternate title) are grouped
// without further corroboration. "Strong" needs an exact normalized match plus
// a shared author or year and must never involve a variant marker.
inline Match MatchMeta(const Meta &a, const Meta &b) {
  Match m;
  const string na = Normalize(a.title);
  const string nb = Normalize(b.title);
  if (na.empty() || nb.empty()) { m.reason = "empty"; return m; }
  const Variant va = DetectVariant(na);
  const Variant vb = DetectVariant(nb);
  if (va != Variant::Main || vb != Variant::Main) {
    if (va != vb) { m.reason = "variant"; return m; }
    if (na == nb) { m.tier = Match::Exact; m.reason = "variant-exact"; return m; }
    m.reason = "variant-different"; return m;
  }
  const string aa = Normalize(a.altTitle);
  const string ab = Normalize(b.altTitle);
  string ra, rb;
  if (na == nb) { ra = "title"; rb = "title"; }
  else if (!aa.empty() && aa == nb) { ra = "alt"; rb = "title"; }
  else if (!ab.empty() && na == ab) { ra = "title"; rb = "alt"; }
  else if (!aa.empty() && aa == ab) { ra = "alt"; rb = "alt"; }
  if (!ra.empty()) {
    m.tier = Match::Exact;
    m.reason = "exact-" + ra;
    return m;
  }
  // Strong: primary vs alternate one-way with author or year corroboration.
  if ((!aa.empty() && aa == nb) || (!ab.empty() && na == ab))
    m.tier = Match::Strong;
  if (m.tier != Match::Strong) { m.reason = "titles-differ"; return m; }
  if (NonEmptyEqual(Normalize(a.author), Normalize(b.author)) ||
      NonEmptyEqual(a.year, b.year) ||
      (!a.externalId.empty() && a.externalId == b.externalId))
    { m.reason = "title-author"; return m; }
  m.tier = Match::None;
  m.reason = "no-corroboration";
  return m;
}

struct Candidate {
  char provider = 0;
  string url, title, altTitle, cover;
  string author, artist, year, format, status, externalId;
};

inline Meta MetaOf(const Candidate &c) {
  Meta m;
  m.title = c.title;
  m.altTitle = c.altTitle;
  m.author = c.author;
  m.artist = c.artist;
  m.year = c.year;
  m.format = c.format;
  m.status = c.status;
  m.externalId = c.externalId;
  return m;
}

struct Group {
  string id;
  vector<Candidate> members;
  string title;
  string reason;
};

struct GroupOutcome {
  vector<Group> groups;
  int rejected = 0;
  map<string, int> rejectReasons;
};

// Groups candidates conservatively. Candidates from different languages are
// never grouped. A provider appears at most once per group. Ambiguous title
// collisions inside the same provider stay separate and are reported.
inline GroupOutcome GroupCandidates(const vector<Candidate> &in, Lang lang) {
  GroupOutcome out;
  const size_t N = in.size();
  struct PreComp {
    string normTitle;
    string normAlt;
    Variant variant = Variant::Main;
  };
  vector<PreComp> pre(N);
  vector<bool> used(N, false);
  // Count each rejected candidate once so rejected never exceeds candidates.
  vector<bool> countedReject(N, false);
  auto rejectAt = [&](size_t idx, const string &why) {
    if (idx < countedReject.size()) {
      if (countedReject[idx]) return;
      countedReject[idx] = true;
    }
    ++out.rejected;
    ++out.rejectReasons[why];
  };
  auto reject = [&](const string &why) {
    ++out.rejected;
    ++out.rejectReasons[why];
  };

  // Single O(N) pass: normalize titles/alts/authors, detect variants, count
  // duplicate normalized titles per provider, and populate blocking indices.
  std::unordered_map<string, int> titleCount;
  titleCount.reserve(N * 2 + 1);
  std::unordered_map<string, vector<size_t>> byNormKey;
  byNormKey.reserve(N * 2 + 1);
  // Track which indices belong to which normalized key without duplicates.
  auto addToBucket = [&](const string &key, size_t idx) {
    if (key.empty()) return;
    auto &vec = byNormKey[key];
    if (vec.empty() || vec.back() != idx) vec.push_back(idx);
  };

  for (size_t i = 0; i < N; ++i) {
    const Candidate &c = in[i];
    if (c.url.empty() || c.title.empty()) {
      // Preserve the reference implementation's conservative ambiguity scan:
      // an entry without URL but with a title is still a potential duplicate
      // title inside its provider, so it must remain visible to checkBucket().
      // It is never collected as a partner because collectKey() skips used
      // indices; used[i] is set below. It is not counted in titleCount, which
      // in the reference also skipped entries with an empty URL.
      if (!c.title.empty()) {
        PreComp &mp = pre[i];
        mp.normTitle = Normalize(c.title);
        mp.normAlt = c.altTitle.empty() ? string() : Normalize(c.altTitle);
        mp.variant = DetectVariant(mp.normTitle);
        addToBucket(mp.normTitle, i);
        if (!mp.normAlt.empty() && mp.normAlt != mp.normTitle)
          addToBucket(mp.normAlt, i);
      }
      used[i] = true;
      reject("missing");
      continue;
    }
    PreComp &pc = pre[i];
    pc.normTitle = Normalize(c.title);
    {
      // Key built on the stack instead of stored in PreComp to keep the
      // transient footprint of GroupCandidates small on Old 3DS.
      string key;
      key.reserve(pc.normTitle.size() + 2);
      key += c.provider;
      key += '\x1f';
      key += pc.normTitle;
      ++titleCount[key];
    }
    if (!locale::ProviderAllowed(lang, c.provider) ||
        locale::ProviderLang(c.provider) != lang) {
      used[i] = true;
      reject("language");
      continue;
    }
    if (pc.normTitle.empty()) {
      used[i] = true;
      reject("empty-title");
      continue;
    }
    pc.normAlt = c.altTitle.empty() ? string() : Normalize(c.altTitle);
    pc.variant = DetectVariant(pc.normTitle);
    addToBucket(pc.normTitle, i);
    if (!pc.normAlt.empty() && pc.normAlt != pc.normTitle)
      addToBucket(pc.normAlt, i);
  }

  auto matchPre = [&](size_t ia, size_t ib) -> Match {
    Match m;
    const PreComp &a = pre[ia];
    const PreComp &b = pre[ib];
    if (a.normTitle.empty() || b.normTitle.empty()) { m.reason = "empty"; return m; }
    if (a.variant != Variant::Main || b.variant != Variant::Main) {
      if (a.variant != b.variant) { m.reason = "variant"; return m; }
      if (a.normTitle == b.normTitle) { m.tier = Match::Exact; m.reason = "variant-exact"; return m; }
      m.reason = "variant-different"; return m;
    }
    const char *ra = nullptr;
    if (a.normTitle == b.normTitle) { ra = "title"; }
    else if (!a.normAlt.empty() && a.normAlt == b.normTitle) { ra = "alt"; }
    else if (!b.normAlt.empty() && a.normTitle == b.normAlt) { ra = "title"; }
    else if (!a.normAlt.empty() && a.normAlt == b.normAlt) { ra = "alt"; }
    if (ra) {
      m.tier = Match::Exact;
      m.reason = string("exact-") + ra;
      return m;
    }
    m.reason = "titles-differ";
    return m;
  };
  auto corroboratesIdx = [&](size_t ix, size_t iy) {
    const Candidate &x = in[ix];
    const Candidate &y = in[iy];
    // Author normalization is done only when corroboration is actually
    // needed (rare), avoiding one stored string per candidate.
    if (!x.author.empty() && !y.author.empty()) {
      const string ax = Normalize(x.author), ay = Normalize(y.author);
      if (!ax.empty() && ax == ay) return true;
    }
    if (!x.year.empty() && x.year == y.year) return true;
    if (!x.externalId.empty() && x.externalId == y.externalId) return true;
    return false;
  };
  auto sameWorkIdx = [&](size_t ix, size_t iy) {
    Match r = matchPre(ix, iy);
    if (r.tier == Match::None) return false;
    if (r.reason.find("author") != string::npos || r.tier == Match::Strong) return true;
    return corroboratesIdx(ix, iy);
  };

  vector<size_t> candIndices;
  vector<size_t> memberIdx;
  out.groups.reserve(N);

  for (size_t i = 0; i < N; ++i) {
    if (used[i]) continue;
    const Candidate &base = in[i];
    const PreComp &bp = pre[i];
    Group g;
    g.members.push_back(base);
    g.title = base.title;
    g.reason = "singleton";
    memberIdx.clear();
    memberIdx.push_back(i);
    used[i] = true;

    // Gather unique candidate indices sharing normalized title/alt with base.
    candIndices.clear();
    auto collectKey = [&](const string &key) {
      if (key.empty()) return;
      auto it = byNormKey.find(key);
      if (it == byNormKey.end()) return;
      for (size_t idx : it->second) {
        if (idx > i && !used[idx]) candIndices.push_back(idx);
      }
    };
    collectKey(bp.normTitle);
    if (!bp.normAlt.empty() && bp.normAlt != bp.normTitle)
      collectKey(bp.normAlt);
    if (candIndices.size() > 1) {
      std::sort(candIndices.begin(), candIndices.end());
      candIndices.erase(std::unique(candIndices.begin(), candIndices.end()), candIndices.end());
    }

    for (size_t j : candIndices) {
      if (used[j]) continue;
      const Candidate &o = in[j];
      if (o.provider == base.provider) continue; // one ref per provider
      bool providerPresent = false;
      for (size_t mi : memberIdx)
        if (in[mi].provider == o.provider) { providerPresent = true; break; }
      if (providerPresent) continue;

      bool matched = false;
      string reason;
      size_t matchedIdx = 0;
      for (size_t mi : memberIdx) {
        Match r = matchPre(mi, j);
        if (r.tier == Match::Exact || r.tier == Match::Strong) {
          matched = true;
          reason = r.reason;
          matchedIdx = mi;
          break;
        }
      }
      if (!matched) continue;

      auto titleKeyCount = [&](size_t idx) {
        string key;
        const PreComp &q = pre[idx];
        key.reserve(q.normTitle.size() + 2);
        key += in[idx].provider;
        key += '\x1f';
        key += q.normTitle;
        auto it = titleCount.find(key);
        return it == titleCount.end() ? 0 : it->second;
      };
      const bool collision = titleKeyCount(j) > 1 || titleKeyCount(matchedIdx) > 1;
      if (collision && !sameWorkIdx(matchedIdx, j)) {
        rejectAt(j, "ambiguous-provider");
        continue;
      }

      // Check only candidates in the same normalized buckets as matchedIdx or j.
      bool ambiguous = false;
      auto checkBucket = [&](const string &key) {
        if (ambiguous || key.empty()) return;
        auto it = byNormKey.find(key);
        if (it == byNormKey.end()) return;
        for (size_t k : it->second) {
          if (k == i || k == j) continue;
          const Candidate &other = in[k];
          if (other.provider == o.provider) {
            bool dup = collision ? sameWorkIdx(matchedIdx, k)
                                 : matchPre(matchedIdx, k).tier != Match::None;
            if (dup) { ambiguous = true; return; }
          }
          if (other.provider == in[matchedIdx].provider) {
            bool dup = collision ? sameWorkIdx(j, k)
                                 : matchPre(j, k).tier != Match::None;
            if (dup) { ambiguous = true; return; }
          }
        }
      };
      checkBucket(pre[matchedIdx].normTitle);
      if (!ambiguous && !pre[matchedIdx].normAlt.empty() && pre[matchedIdx].normAlt != pre[matchedIdx].normTitle)
        checkBucket(pre[matchedIdx].normAlt);
      if (!ambiguous && pre[j].normTitle != pre[matchedIdx].normTitle)
        checkBucket(pre[j].normTitle);
      if (!ambiguous && !pre[j].normAlt.empty() && pre[j].normAlt != pre[j].normTitle)
        checkBucket(pre[j].normAlt);

      if (ambiguous) {
        rejectAt(j, "ambiguous-provider");
        continue;
      }
      g.members.push_back(o);
      memberIdx.push_back(j);
      g.reason = reason;
      used[j] = true;
    }
    vector<string> refIds;
    refIds.reserve(g.members.size());
    for (const auto &m : g.members) refIds.push_back(uid::RefId(m.provider, m.url));
    g.id = uid::LogicalId(refIds, lang);
    out.groups.push_back(std::move(g));
  }
  return out;
}

// Two series URL are reliably the same work only when they come from two
// providers of the same content language and share the exact slug key.
inline string SeriesKey(const string &url) {
  if (!series(url, base(url))) return "";
  char p = providerOf(url);
  string slug = p == 'I' ? seriesIdSlug(url) : last(withoutSlash(url));
  if (p == 'K' && slug.rfind('.') != string::npos) slug.resize(slug.rfind('.'));
  for (char &c : slug) c = (char)tolower((unsigned char)c);
  if (slug == "takopi-s-original-sin" || slug == "takopis-original-sin" ||
      slug == "takopii-no-genzai" || slug == "takopi-no-genzai")
    return "takopi";
  return slug;
}

inline bool ReliableAlternate(const string &a, const string &b) {
  if (providerOf(a) == providerOf(b)) return false;
  const char pa = providerOf(a), pb = providerOf(b);
  const Lang la = locale::ProviderLang(pa), lb = locale::ProviderLang(pb);
  if (la != lb) return false;
  const string ka = SeriesKey(a), kb = SeriesKey(b);
  return !ka.empty() && ka == kb;
}

} // namespace grp
} // namespace m3
