// Pure language and provider policy. No 3DS dependencies.
// R08D: UI language (es/en/ru) stays independent from content language
// (es/en/ru). Content language selects and isolates the providers.
// Russian content has two providers (ReManga R and MangaLib M).
#pragma once
#include "manga_parse.h"

namespace m3 {
namespace locale {

enum class Lang { Es, En, Ru, Fr, PtBr, It };

inline const char *Code(Lang lang) {
  return lang == Lang::En ? "en" : lang == Lang::Ru ? "ru" : lang == Lang::Fr ? "fr" : lang == Lang::PtBr ? "pt-br" : lang == Lang::It ? "it" : "es";
}

inline Lang FromCode(const string &code, Lang fallback) {
  string c;
  for (char ch : code) c += (char)tolower((unsigned char)ch);
  if (c.size() >= 2) c.resize(2);
  if (c == "es") return Lang::Es;
  if (c == "en") return Lang::En;
  if (c == "ru") return Lang::Ru;
  return fallback;
}

inline bool IsContentLang(Lang lang) { return lang == Lang::Es || lang == Lang::En || lang == Lang::Ru; }

// Content language of a provider: English K/P, Spanish L/I, Russian R/M.
inline Lang ProviderLang(char provider) {
  return provider == 'K' || provider == 'P' ? Lang::En
       : (provider == 'R' || provider == 'M') ? Lang::Ru : Lang::Es;
}

inline bool ProviderAllowed(Lang content, char provider) {
  if (!IsContentLang(content)) return false;
  if (provider != 'K' && provider != 'P' && provider != 'L' && provider != 'I' &&
      provider != 'R' && provider != 'M') return false;
  return ProviderLang(provider) == content;
}

inline List ProvidersFor(Lang content) {
  if (content == Lang::En) return {P, K};
  if (content == Lang::Es) return {L, I};
  if (content == Lang::Ru) return {RSITE, MSITE};
  return {};
}

inline List ProvidersExcept(Lang content, char provider) {
  List out;
  for (const auto &b : ProvidersFor(content))
    if (providerOf(b) != provider) out.push_back(b);
  return out;
}

// Preferred provider key per content language: "auto" or one provider letter.
inline string PrefKey(Lang content) {
  return content == Lang::En ? "prefEn" : content == Lang::Ru ? "prefRu" : "prefEs";
}

// Returns 'A' for automatic or the provider letter when it belongs to content.
inline char ParsePref(const List &value, Lang content) {
  if (value.empty() || !IsContentLang(content)) return 'A';
  const string &s = value[0];
  if (s == "auto") return 'A';
  if (s.size() != 1) return 'A';
  char p = (char)toupper((unsigned char)s[0]);
  if (!ProviderAllowed(content, p)) return 'A';
  return p;
}

inline Lang languageContent(const List &language) {
  if (!language.empty() && IsContentLang(FromCode(language[0], Lang::Es)))
    return FromCode(language[0], Lang::Es);
  return Lang::Es;
}

inline bool parseContentCode(const List &content, Lang &out) {
  if (content.empty()) return false;
  if (content[0] == "es") { out = Lang::Es; return true; }
  if (content[0] == "en") { out = Lang::En; return true; }
  if (content[0] == "ru") { out = Lang::Ru; return true; }
  return false;
}

// Read-only migration of the old source/source2 mode when contentLang is absent.
// Never writes source/source2 or any user data.
inline Lang MigrateContent(const List &content, const List &source2,
                           const List &source, const List &language) {
  Lang value = Lang::Es;
  if (parseContentCode(content, value)) return value;
  const Lang ui = languageContent(language);
  int mode = -1;
  if (!source2.empty()) {
    const string &s = source2[0];
    if (s.size() == 1 && s[0] >= '0' && s[0] <= '6') mode = s[0] - '0';
  } else if (!source.empty()) {
    const string &s = source[0];
    // Legacy source: 1 -> MangaKatana, 2 -> MangaPill, otherwise English auto.
    if (s == "1" || s == "2") return Lang::En;
    return Lang::En;
  }
  if (mode == 0 || mode == 5 || mode == 6) return Lang::Es;
  if (mode == 1 || mode == 3 || mode == 4) return Lang::En;
  if (mode == 2) return ui;
  return ui;
}

// Filters a saved/history view to the active content language.
// Local files (non-URLs) are always kept. The caller never writes this view back.
inline List FilterContentUrls(const List &raw, Lang content) {
  List out;
  for (const auto &u : raw) {
    if (!starts(u, "https://")) { out.push_back(u); continue; }
    if (ProviderAllowed(content, providerOf(u))) out.push_back(u);
  }
  return out;
}

} // namespace locale
} // namespace m3
