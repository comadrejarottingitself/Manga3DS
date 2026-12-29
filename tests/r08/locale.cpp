#include "manga_locale.h"
#include "manga_translations.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <set>
using namespace m3;
using namespace m3::locale;

static List one(const char *s) { return {std::string(s)}; }

int main() {
  // Language codes and the two independent axes.
  assert(std::string(Code(Lang::Es)) == "es");
  assert(std::string(Code(Lang::En)) == "en");
  assert(std::string(Code(Lang::Ru)) == "ru");
  assert(FromCode("es", Lang::En) == Lang::Es);
  assert(FromCode("EN", Lang::Es) == Lang::En);
  assert(FromCode("es-ES", Lang::En) == Lang::Es);
  assert(FromCode("ru", Lang::Es) == Lang::Ru);
  assert(FromCode("xx", Lang::Es) == Lang::Es);
  assert(IsContentLang(Lang::Es) && IsContentLang(Lang::En) && IsContentLang(Lang::Ru));

  // Provider language mapping: EN = K/P, ES = L/I, RU = ReManga (R) + MangaLib (M).
  assert(ProviderLang('K') == Lang::En && ProviderLang('P') == Lang::En);
  assert(ProviderLang('L') == Lang::Es && ProviderLang('I') == Lang::Es);
  assert(ProviderLang('R') == Lang::Ru && ProviderLang('M') == Lang::Ru);
  assert(ProviderAllowed(Lang::En, 'K') && ProviderAllowed(Lang::En, 'P'));
  assert(ProviderAllowed(Lang::Es, 'L') && ProviderAllowed(Lang::Es, 'I'));
  assert(ProviderAllowed(Lang::Ru, 'R') && ProviderAllowed(Lang::Ru, 'M'));
  assert(!ProviderAllowed(Lang::En, 'L') && !ProviderAllowed(Lang::Es, 'P'));
  assert(!ProviderAllowed(Lang::Ru, 'K') && !ProviderAllowed(Lang::Ru, 'L') && !ProviderAllowed(Lang::Ru, 'I'));
  assert(!ProviderAllowed(Lang::En, 'R') && !ProviderAllowed(Lang::Es, 'R'));
  assert(!ProviderAllowed(Lang::En, 'M') && !ProviderAllowed(Lang::Es, 'M'));
  assert(!ProviderAllowed(Lang::Es, 'X'));
  assert(ProvidersFor(Lang::Es) == List({L, I}));
  assert(ProvidersFor(Lang::En) == List({P, K}));
  assert(ProvidersFor(Lang::Ru) == List({RSITE, MSITE}));
  assert(ProvidersExcept(Lang::Es, 'L') == List({I}));
  assert(ProvidersExcept(Lang::Es, 'I') == List({L}));
  assert(ProvidersExcept(Lang::En, 'P') == List({K}));
  assert(ProvidersExcept(Lang::En, 'K') == List({P}));
  assert(ProvidersExcept(Lang::Ru, 'R') == List({MSITE}));
  assert(ProvidersExcept(Lang::Ru, 'M') == List({RSITE}));
  assert(ProvidersExcept(Lang::En, 'L') == List({P, K}));

  // Independent preferred-provider keys: "auto" or a provider of that language.
  assert(PrefKey(Lang::Es) == "prefEs" && PrefKey(Lang::En) == "prefEn" && PrefKey(Lang::Ru) == "prefRu");
  assert(ParsePref(one("R"), Lang::Ru) == 'R');
  assert(ParsePref(one("r"), Lang::Ru) == 'R');
  assert(ParsePref(one("M"), Lang::Ru) == 'M');
  assert(ParsePref(one("m"), Lang::Ru) == 'M');
  assert(ParsePref(one("R"), Lang::En) == 'A' && ParsePref(one("K"), Lang::Ru) == 'A');
  assert(ParsePref(one("M"), Lang::En) == 'A' && ParsePref(one("M"), Lang::Es) == 'A');
  assert(ParsePref(List(), Lang::En) == 'A');
  assert(ParsePref(one("auto"), Lang::Es) == 'A');
  assert(ParsePref(one("L"), Lang::Es) == 'L');
  assert(ParsePref(one("i"), Lang::Es) == 'I');
  assert(ParsePref(one("K"), Lang::En) == 'K');
  assert(ParsePref(one("P"), Lang::En) == 'P');
  assert(ParsePref(one("L"), Lang::En) == 'A');
  assert(ParsePref(one("K"), Lang::Es) == 'A');
  assert(ParsePref(one("Z"), Lang::En) == 'A');

  // Compatibility migration of the old source/source2 modes. Inputs never change.
  assert(MigrateContent(one("es"), one("1"), List(), one("en")) == Lang::Es);
  assert(MigrateContent(one("en"), one("0"), List(), one("es")) == Lang::En);
  for (auto mode : {"0", "5", "6"}) {
    List s2 = one(mode), s1;
    assert(MigrateContent(List(), s2, s1, one("en")) == Lang::Es);
    assert(s2 == one(mode));
  }
  for (auto mode : {"1", "3", "4"}) {
    List s2 = one(mode), s1;
    assert(MigrateContent(List(), s2, s1, one("es")) == Lang::En);
  }
  // Mode 2 (all sources) follows the UI language; absent/invalid also follows it.
  assert(MigrateContent(List(), one("2"), List(), one("en")) == Lang::En);
  assert(MigrateContent(List(), one("2"), List(), one("es")) == Lang::Es);
  assert(MigrateContent(List(), List(), List(), one("en")) == Lang::En);
  assert(MigrateContent(List(), List(), List(), one("es")) == Lang::Es);
  assert(MigrateContent(List(), List(), List(), List()) == Lang::Es);
  assert(MigrateContent(List(), one("9"), List(), one("es")) == Lang::Es);
  // Legacy single-key source was always an English provider/auto mode.
  assert(MigrateContent(List(), List(), one("1"), one("es")) == Lang::En);
  assert(MigrateContent(List(), List(), one("2"), one("es")) == Lang::En);
  // Russian UI is not a content language; fallback is Spanish.
  assert(MigrateContent(List(), List(), List(), one("ru")) == Lang::Ru);
  assert(MigrateContent(one("ru"), one("5"), List(), one("en")) == Lang::Ru);
  // Invalid contentLang value is ignored and derived again.
  assert(MigrateContent(one("xx"), one("5"), List(), one("en")) == Lang::Es);

  // View filtering never mutates the disk list and keeps local files.
  const string enA = K + "/manga/nana.123", enB = P + "/manga/1/nana";
  const string esA = L + "/manga/nciqcwcvc2/berserk/", esB = I + "/ver/manga/Berserk/abc";
  const string ruA = RSITE + "/titles/berserk";
  const string ruB = MSITE + "/manga/berserk";
  List raw = {enA, esA, "local book.cbz", esB, ruA, ruB, enB};
  const List rawCopy = raw;
  assert(FilterContentUrls(raw, Lang::En) == List({enA, "local book.cbz", enB}));
  assert(FilterContentUrls(raw, Lang::Es) == List({esA, "local book.cbz", esB}));
  assert(FilterContentUrls(raw, Lang::Ru) == List({"local book.cbz", ruA, ruB}));
  assert(raw == rawCopy);

  // Translation table: every entry has Spanish, English and Russian, keys unique.
  size_t count = 0;
  const TextEntry *entries = Entries(count);
  // R12-FINAL had 258 entries including three byte-identical duplicates.
  // Final release has exactly 255 unique entries (R08D expected 194).
  assert(count >= 267 && entries != nullptr);
  std::set<std::string> keys;
  for (size_t i = 0; i < count; ++i) {
    assert(entries[i].es && entries[i].es[0]);
    assert(entries[i].en && entries[i].en[0]);
    assert(entries[i].ru && entries[i].ru[0]);
    assert(entries[i].fr && entries[i].fr[0]);
    assert(entries[i].pt && entries[i].pt[0]);
    assert(keys.insert(entries[i].es).second);
  }
  assert(Translate(Lang::En, "Tamano no disponible") == "Size unavailable");
  assert(Translate(Lang::Ru, "Archivos eliminados: ") == "Удалено файлов: ");
  assert(Translate(Lang::En, "Tamano eliminado: ") == "Deleted size: ");
  assert(Translate(Lang::Es, "Inicio") == "Inicio");
  assert(Translate(Lang::En, "Inicio") == "Home");
  assert(Translate(Lang::Ru, "Inicio") == "Главная");
  assert(Translate(Lang::Ru, "Guardados") == "Сохранённые");
  assert(Translate(Lang::En, "Fuente   /   LeerCapitulo") == "Source   /   LeerCapitulo");
  assert(Translate(Lang::Ru, "Fuente   /   LeerCapitulo") == "Источник   /   LeerCapitulo");
  assert(Translate(Lang::Ru, "Busqueda") == "Поиск");
  assert(Translate(Lang::En, "Busqueda unificada") == "Unified search");
  assert(Translate(Lang::Ru, "Busqueda unificada") == "Единый поиск");
  assert(Translate(Lang::En, "Disponible en ") == "Available on ");
  assert(Translate(Lang::En, "Texto sin traducir") == "Texto sin traducir");
  assert(Translate(Lang::Ru, "Texto sin traducir") == "Texto sin traducir");
  assert(std::strcmp(TranslateCStr(Lang::Ru, "Controles"), "Управление") == 0);
  assert(std::strcmp(TranslateCStr(Lang::En, "Controles"), "Controls") == 0);
  assert(std::strcmp(TranslateCStr(Lang::Ru, "Zoom +"), "Масштаб +") == 0);
  assert(std::strcmp(TranslateCStr(Lang::Ru, "desconocido"), "desconocido") == 0);
  // Russian is now offered; content language remains independent (es/en only).
  assert(UiLanguageAvailable(Lang::Ru));
  const auto &ui = AvailableUiLanguages();
  assert(ui == std::vector<Lang>({Lang::Es,Lang::En,Lang::Ru,Lang::Fr,Lang::PtBr,Lang::It}));
  assert(std::strcmp(UiLanguageLabel(Lang::Es), "Espanol") == 0);
  assert(std::strcmp(UiLanguageLabel(Lang::En), "English") == 0);
  assert(std::strcmp(UiLanguageLabel(Lang::Ru), "Russian") == 0);
  assert(Translate(Lang::Ru, UiLanguageLabel(Lang::Ru)) == "Русский");
  assert(Translate(Lang::Es, "Ruso  (ReManga)") == "Ruso  (ReManga)");
  assert(Translate(Lang::En, "Ruso  (ReManga)") == "Russian  (ReManga)");
  assert(Translate(Lang::Ru, "Ruso  (ReManga)") == "Русский  (ReManga)");
  assert(Translate(Lang::Es, "Ruso  (ReManga, MangaLib)") == "Ruso  (ReManga, MangaLib)");
  assert(Translate(Lang::En, "Ruso  (ReManga, MangaLib)") == "Russian  (ReManga, MangaLib)");
  assert(Translate(Lang::Ru, "Ruso  (ReManga, MangaLib)") == "Русский  (ReManga, MangaLib)");
  assert(Translate(Lang::Es, "Novedades / MangaLib") == "Novedades / MangaLib");
  assert(Translate(Lang::En, "Novedades / MangaLib") == "New releases / MangaLib");
  assert(Translate(Lang::Ru, "Novedades / MangaLib") == "Новинки / MangaLib");
  assert(IsContentLang(Lang::Ru) && ProvidersFor(Lang::Ru) == List({RSITE, MSITE}));

  std::cout << "PASS R08D locale: es/en/ru UI and content, strict provider isolation and "
            << count << " translation entries\n";
  return 0;
}
