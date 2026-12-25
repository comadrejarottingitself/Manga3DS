// Manga3DS R08E chapter correspondence. Pure parsing of chapter URLs/titles.
// Never assumes equivalence from list position. Ambiguous stays ambiguous.
#pragma once
#include "manga_grouping.h"
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace m3 {
namespace chap {
using std::string;
using std::vector;

enum class Kind { Number, Special, Unknown };

struct Key {
  Kind kind = Kind::Unknown;
  string number;   // normalized decimal: "2", "12.5"
  string numberRaw; // digits before normalization (ambiguity detection)
  string volume;   // normalized volume if known
  int part = 0;    // 0 = whole chapter, 2 = second part
  int parts = 0;   // 0 = unknown/whole, N = split in N parts
  string tag;      // "", "prologue", "extras", "omake", "special"
  string raw;
};

enum class Match { Different = 0, Ambiguous = 1, Same = 2 };

inline string NormalizeNumber(string n) {
  // Convert "02", "2.0", "2.50" to canonical decimal text.
  // A comma is a legitimate decimal separator in ES/RU chapter lists, so
  // "2,5" and "2.5" are the same number. A hyphen is a range ("2-3"), never
  // a decimal point: it is rejected instead of silently collapsing to "2.3".
  string s;
  bool digit = false;
  for (char c : n) {
    if (isdigit((unsigned char)c)) { s += c; digit = true; }
    else if (c == '.' || c == ',') s += '.';
    else return "";
  }
  if (s.empty() || !digit) return "";
  const size_t dot = s.find('.');
  if (dot != string::npos) {
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
  }
  size_t i = 0;
  while (i + 1 < s.size() && s[i] == '0' && s[i + 1] != '.') ++i;
  s = s.substr(i);
  return s;
}

// Folds precomposed Latin letters (upper and lower case, including accented
// capitals such as PRÓLOGO) to their base letter so tag detection is
// case- and accent-insensitive. Cyrillic is handled by the caller.
inline unsigned FoldLatin(unsigned cp) {
  if (cp >= 0xC0 && cp <= 0xC5) return 'a';
  if (cp == 0xC6) return 'a';
  if (cp == 0xC7) return 'c';
  if (cp >= 0xC8 && cp <= 0xCB) return 'e';
  if (cp >= 0xCC && cp <= 0xCF) return 'i';
  if (cp == 0xD0) return 'd';
  if (cp == 0xD1) return 'n';
  if (cp >= 0xD2 && cp <= 0xD6) return 'o';
  if (cp == 0xD8) return 'o';
  if (cp >= 0xD9 && cp <= 0xDC) return 'u';
  if (cp == 0xDD) return 'y';
  if (cp >= 0xE0 && cp <= 0xE5) return 'a';
  if (cp == 0xE6) return 'a';
  if (cp == 0xE7) return 'c';
  if (cp >= 0xE8 && cp <= 0xEB) return 'e';
  if (cp >= 0xEC && cp <= 0xEF) return 'i';
  if (cp == 0xF0) return 'd';
  if (cp == 0xF1) return 'n';
  if (cp >= 0xF2 && cp <= 0xF6) return 'o';
  if (cp == 0xF8) return 'o';
  if (cp >= 0xF9 && cp <= 0xFC) return 'u';
  if (cp == 0xFD || cp == 0xFF) return 'y';
  if (cp < 0x100 || cp > 0x17F) return cp;
  if (cp <= 0x105) return 'a';
  if (cp <= 0x10D) return 'c';
  if (cp <= 0x111) return 'd';
  if (cp <= 0x11B) return 'e';
  if (cp <= 0x123) return 'g';
  if (cp <= 0x127) return 'h';
  if (cp <= 0x131) return 'i';
  if (cp <= 0x135) return 'j';
  if (cp <= 0x138) return 'k';
  if (cp <= 0x142) return 'l';
  if (cp <= 0x14B) return 'n';
  if (cp <= 0x151) return 'o';
  if (cp <= 0x153) return 'o';
  if (cp <= 0x159) return 'r';
  if (cp <= 0x161) return 's';
  if (cp <= 0x167) return 't';
  if (cp <= 0x173) return 'u';
  if (cp <= 0x175) return 'w';
  if (cp <= 0x17E) return 'y';
  return 'z';
}

inline string Lower(string s) {
  string out;
  size_t i = 0;
  while (i < s.size()) {
    unsigned cp = grp::DecodeUtf8(s, i);
    if (cp >= 'A' && cp <= 'Z') cp += 32;
    else if (cp >= 0x410 && cp <= 0x42F) cp += 32;
    else if (cp == 0x401) cp = 0x435;
    else if (cp == 0x451) cp = 0x435;
    else if (cp >= 0xC0 && cp <= 0x17F) cp = FoldLatin(cp);
    grp::AppendUtf8(out, cp);
  }
  return out;
}

inline bool Contains(const string &s, const char *needle) {
  return s.find(needle) != string::npos;
}

inline string NormalizeVolume(const string &v) {
  if (v.empty() || v == "0" || v == "null") return "";
  return NormalizeNumber(v);
}

inline string DetectTag(const string &text) {
  const string t = Lower(text);
  if (Contains(t, "prologue") || Contains(t, "prologo") || Contains(t, "prólogo") ||
      Contains(t, "пролог") || Contains(t, "prologo") || Contains(t, "начало"))
    return "prologue";
  if (Contains(t, "omake") || Contains(t, "ома́кэ") || Contains(t, "омакэ"))
    return "omake";
  if (Contains(t, "extra") || Contains(t, "экстра") || Contains(t, "бонус") ||
      Contains(t, "дополнительн") || Contains(t, "especial") || Contains(t, "special") ||
      Contains(t, "side story") || Contains(t, "sidestory"))
    return "extras";
  return "";
}

// Extracts a split-part marker ("2/2", "part 2", "parte 2", "часть 2").
inline bool DetectPart(const string &text, int &part, int &parts) {
  const string t = " " + Lower(text) + " ";
  // "(2/2)", " 2/2 ", "(10/12)": one or two digits on each side.
  for (size_t i = 0; i < t.size(); ++i) {
    if (!isdigit((unsigned char)t[i])) continue;
    size_t j = i;
    int a = 0;
    while (j < t.size() && isdigit((unsigned char)t[j])) { a = a * 10 + (t[j] - '0'); ++j; }
    if (j >= t.size() || t[j] != '/') { i = j; continue; }
    size_t k = j + 1;
    if (k >= t.size() || !isdigit((unsigned char)t[k])) { i = j; continue; }
    int b = 0;
    while (k < t.size() && isdigit((unsigned char)t[k])) { b = b * 10 + (t[k] - '0'); ++k; }
    if (i > 0 && (isalnum((unsigned char)t[i - 1]) || t[i - 1] == '.')) { i = k; continue; }
    if (k < t.size() && (isalnum((unsigned char)t[k]) || t[k] == '.')) { i = k; continue; }
    if (a >= 1 && b >= 2 && a <= b && b <= 99) { part = a; parts = b; return true; }
    i = k;
  }
  static const char *words[] = {"part", "parte", "часть", "part."};
  for (const char *w : words) {
    size_t at = 0;
    const string needle = string(" ") + w;
    while ((at = t.find(needle, at)) != string::npos) {
      size_t p = at + needle.size();
      while (p < t.size() && t[p] == ' ') ++p;
      if (p < t.size() && isdigit((unsigned char)t[p])) {
        int v = 0;
        while (p < t.size() && isdigit((unsigned char)t[p])) { v = v * 10 + (t[p] - '0'); ++p; }
        if (v >= 1 && v <= 50) { part = v; parts = 0; return true; }
      }
      at += needle.size();
    }
  }
  return false;
}

inline string DetectVolumeFromText(const string &text) {
  const string t = " " + Lower(text) + " ";
  static const char *words[] = {"vol.", "vol ", "volume ", "volumen ", "tomo ", "том ", "том."};
  for (const char *w : words) {
    size_t at = 0;
    const string needle = string(" ") + w;
    while ((at = t.find(needle, at)) != string::npos) {
      size_t p = at + needle.size();
      while (p < t.size() && t[p] == ' ') ++p;
      if (p < t.size() && isdigit((unsigned char)t[p])) {
        string v;
        while (p < t.size() && (isdigit((unsigned char)t[p]) || t[p] == '.')) { v += t[p]; ++p; }
        const string n = NormalizeNumber(v);
        if (!n.empty()) return n;
      }
      at += needle.size();
    }
  }
  return "";
}

inline Key Parse(const string &chapterUrl, const string &title = "") {
  Key k;
  k.raw = chapterUrl;
  const char p = providerOf(chapterUrl);
  string text = withoutSlash(chapterUrl);
  string n = num(chapterUrl);
  string vol;
  if (p == 'M' && starts(text, withoutSlash(MSITE) + "/manga/"))
    vol = NormalizeVolume(mangaLibChapterVolume(text));
  const string tail = last(text);
  const string hint = tail + " " + title;
  k.tag = DetectTag(hint);
  if (DetectPart(title.empty() ? tail : title, k.part, k.parts)) {
    // Remove split suffix from the number if the provider gave it embedded.
    const size_t slash = n.find('/');
    if (slash != string::npos) n = n.substr(0, slash);
  }
  if (vol.empty()) vol = DetectVolumeFromText(title);
  if (vol.empty()) vol = DetectVolumeFromText(text);
  k.volume = vol;
  string clean = n;
  if (!clean.empty()) {
    size_t slash = clean.find('/');
    if (slash != string::npos) clean = clean.substr(0, slash);
  }
  const string norm = NormalizeNumber(clean);
  if (!norm.empty()) {
    k.kind = Kind::Number;
    k.number = norm;
    k.numberRaw = clean;
    return k;
  }
  if (!k.tag.empty()) {
    k.kind = Kind::Special;
    return k;
  }
  return k;
}

inline int CompareParts(const Key &a, const Key &b) {
  // 0 = equal, 1 = ambiguous, 2 = different
  if (a.part == 0 && b.part == 0) return 0;
  // A whole chapter and a split part are never assumed equal, even when the
  // split total is unknown: they stay ambiguous and are not auto-restored.
  if (a.part == 0 || b.part == 0) return 1;
  if (a.parts && b.parts && a.parts != b.parts) return 2;
  return a.part == b.part ? 0 : 2;
}

// "2.10" vs "2.1" both collapse to 2.1 as a decimal, but a provider may mean
// "chapter 2, part 10". Two raw numbers that differ only by trailing zeros in
// a multi-digit fraction are therefore ambiguous, never Same.
inline bool TrailingZeroConflict(const string &a, const string &b) {
  if (a.empty() || b.empty() || a == b) return false;
  const size_t da = a.find('.'), db = b.find('.');
  const string fa = da == string::npos ? string() : a.substr(da + 1);
  const string fb = db == string::npos ? string() : b.substr(db + 1);
  if (fa.empty() || fb.empty()) return false;
  const bool za = fa.size() > 1 && fa.back() == '0';
  const bool zb = fb.size() > 1 && fb.back() == '0';
  if (!za && !zb) return false;
  // Only ambiguous when the stripped forms are the same number.
  auto strip = [](const string &s) {
    string out = s;
    if (out.find('.') != string::npos) {
      while (!out.empty() && out.back() == '0') out.pop_back();
      if (!out.empty() && out.back() == '.') out.pop_back();
    }
    return out;
  };
  return strip(a) == strip(b);
}

inline Match Compare(const Key &a, const Key &b) {
  if (a.kind == Kind::Unknown || b.kind == Kind::Unknown) return Match::Ambiguous;
  if (!a.volume.empty() && !b.volume.empty() && a.volume != b.volume)
    return Match::Different;
  if (a.kind == Kind::Special || b.kind == Kind::Special) {
    if (a.kind != b.kind) return Match::Ambiguous;
    if (a.tag.empty() || b.tag.empty()) return Match::Ambiguous;
    if (a.tag != b.tag) return Match::Different;
    const int parts = CompareParts(a, b);
    if (parts == 2) return Match::Different;
    if (parts == 1) return Match::Ambiguous;
    return Match::Same;
  }
  if (a.number != b.number) return Match::Different;
  if (TrailingZeroConflict(a.numberRaw, b.numberRaw)) return Match::Ambiguous;
  if (a.tag != b.tag) {
    // Prologue labelled as chapter 0 by one source is not safely equivalent.
    if (a.tag.empty() || b.tag.empty()) return Match::Ambiguous;
    return Match::Different;
  }
  const int parts = CompareParts(a, b);
  if (parts == 2) return Match::Different;
  if (parts == 1) return Match::Ambiguous;
  // A provider that does not encode volume (ReManga) stays compatible with a
  // provider that does; only two known, different volumes are rejected.
  return Match::Same;
}

// Unique exact equivalence only. Returns index, -1 none, -2 ambiguous.
inline int FindEquivalent(const vector<Key> &known, const Key &target) {
  if (target.kind == Kind::Unknown) return -1;
  int same = 0, ambiguous = 0;
  for (size_t i = 0; i < known.size(); ++i) {
    const Match m = Compare(known[i], target);
    if (m == Match::Same) { ++same; if (same > 1) return -2; }
    else if (m == Match::Ambiguous) ++ambiguous;
  }
  if (same == 1) return ambiguous > 0 ? -2 : (int)(std::find_if(known.begin(), known.end(),
      [&](const Key &k) { return Compare(k, target) == Match::Same; }) - known.begin());
  return ambiguous > 0 ? -2 : -1;
}

} // namespace chap
} // namespace m3
