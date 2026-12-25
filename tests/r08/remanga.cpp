#include "manga_locale.h"
#include "manga_remanga.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <set>
using namespace m3;
using namespace m3::locale;

static const char *kSearch = R"JSON({"meta":{"total_items":2,"total_pages":1,"page":1},"results":[
{"id":9879,"dir":"berserk-test","main_name":"Берсерк \u2116 1","secondary_name":"Berserk","cover":{"high":"/media/titles/berserk/high.jpg","mid":"/media/mid.jpg"}},
{"id":9880,"dir":"second_title","main_name":"Второй","cover":{"high":"https://remanga.org/media/titles/second/high.jpg"}}]})JSON";

static const char *kTitle = R"JSON({"meta":{},"id":9879,"dir":"berserk-test","main_name":"Берсерк",
"description":"<p>Описание &amp; тест &laquo;меча&raquo;.</p>","cover":{"high":"/media/titles/berserk/high.jpg"},
"branches":[{"id":11,"count_chapters":2},{"id":22,"count_chapters":3}]})JSON";

static const char *kChapters1 = R"JSON({"next":2,"previous":null,"results":[
{"id":103,"tome":1,"chapter":"2.5","name":"Экстра","is_paid":true,"is_bought":true,"upload_date":"2025-01-01T00:00:00"},
{"id":102,"tome":1,"chapter":"2","name":"Платная","is_paid":true,"is_bought":false},
{"id":101,"tome":1,"chapter":"1","name":"Начало","is_paid":false,"is_bought":false}]})JSON";

static const char *kChapters2 = R"JSON({"next":null,"previous":1,"results":[
{"id":104,"tome":1,"chapter":"10","name":"Финал","is_paid":false}]})JSON";

static const char *kPages = R"JSON({"id":101,"tome":1,"chapter":"1","is_paid":false,
"server":{"id":5,"name":"img3","link":"https://img3.reimg.org/","fallback_link":"https://img3.reimg2.org/"},
"pages":[[
 {"id":2,"link":"https://img3.reimg2.org/images/9879/a/p2.webp","width":800,"height":4000},
 {"id":1,"link":"/images/9879/a/p1.webp","width":800,"height":4000}
],[
 {"id":3,"link":"https://img3.reimg2.org/images/9879/a/p3.webp","width":800,"height":4000},
 {"id":2,"link":"https://img3.reimg2.org/images/9879/a/p2.webp","width":800,"height":4000}]]})JSON";

static const char *kPaidPages = R"JSON({"id":102,"is_paid":true,"pages":[[{"id":1,"link":"https://img3.reimg2.org/x.jpg"}]]})JSON";

int main() {
  // Provider identity, URLs and metadata for future grouping.
  assert(providerOf(RAPI + "/api/v2/titles/berserk-test/") == 'R');
  assert(providerOf(RSITE + "/titles/berserk-test") == 'R');
  assert(providerOf("https://img3.reimg2.org/images/1/x.webp") == 'R');
  assert(providerOf("https://img3.reimg.org/images/1/x.webp") == 'R');
  assert(providerOf(RSITE + "/media/titles/x.jpg") == 'R');
  assert(base(RSITE + "/titles/x") == RSITE);
  assert(providerLabel(RSITE + "/titles/x") == "ReManga");
  assert(providerLang(RSITE + "/titles/x") == "RU");
  const string parent = remangaSeriesUrl("berserk-test");
  assert(parent == RSITE + "/titles/berserk-test");
  assert(series(parent, base(parent)));
  assert(seriesIdSlug(parent) == "berserk-test");
  const string chap = remangaChapterUrl("berserk-test", "12.5", "555");
  assert(chap == RSITE + "/manga/berserk-test/12.5-555");
  assert(chapterOf(chap, parent));
  assert(!chapterOf(remangaChapterUrl("other", "1", "555"), parent));
  assert(!chapterOf(remangaChapterUrl("berserk-test", "1", "x"), parent));
  assert(num(chap) == "12.5");
  assert(num(parent) == "berserk-test");
  assert(remangaApiUrl(parent) == RAPI + "/api/v2/titles/berserk-test/");
  assert(remangaApiUrl(chap) == RAPI + "/api/v2/titles/chapters/555/");
  const string dated = remangaSeriesUrl("<13.10.2026>dated-title");
  assert(series(dated, base(dated)));
  assert(remangaApiUrl(dated) == RAPI + "/api/v2/titles/%3C13.10.2026%3Edated-title/");
  vector<RemangaCard> datedCards;
  assert(remangaParseCards(R"JSON({"results":[{"dir":"<01.02.2026>catalog-title","main_name":"Каталог","cover":{"mid":"/media/x.webp"}}]})JSON", datedCards));
  assert(datedCards.size() == 1 && datedCards[0].url == remangaSeriesUrl("<01.02.2026>catalog-title"));
  assert(datedCards[0].cover == RSITE + "/media/x.webp");
  assert(remangaApiUrl("https://img3.reimg2.org/x.webp") == "https://img3.reimg2.org/x.webp");
  List direct = links("<a href='" + chap + "'>", base(chap), parent);
  assert(direct.size() == 1 && direct[0] == chap);
  assert(num(chap) == "12.5");

  // Search/catalog JSON.
  vector<RemangaCard> cards;
  assert(remangaParseCards(kSearch, cards));
  assert(cards.size() == 2);
  assert(cards[0].url == parent && cards[0].cover == RSITE + "/media/titles/berserk/high.jpg");
  assert(cards[1].url == remangaSeriesUrl("second_title"));
  assert(cards[1].cover == RSITE + "/media/titles/second/high.jpg");

  // Title JSON: cover, clean description, largest branch.
  RemangaTitleInfo info;
  assert(remangaParseTitle(kTitle, info));
  assert(info.dir == "berserk-test" && info.branchId == 22 && info.branchCount == 2);
  assert(info.cover == RSITE + "/media/titles/berserk/high.jpg");
  assert(info.description == "Описание & тест &laquo;меча&raquo;.");

  // Chapters: pagination, ascending sort, free/bought filtering and no paywall bypass.
  vector<RemangaChapter> all, part;
  bool more = false;
  assert(remangaParseChapters(kChapters1, "berserk-test", part, more) && more);
  all = part;
  assert(part.size() == 2); // id 102 paid and not bought is skipped
  assert(remangaParseChapters(kChapters2, "berserk-test", part, more) && !more);
  all.insert(all.end(), part.begin(), part.end());
  std::stable_sort(all.begin(), all.end(), remangaChapterLess);
  assert(all.size() == 3);
  assert(all[0].number == "1" && all[1].number == "2.5" && all[2].number == "10");
  assert(all[0].url == RSITE + "/manga/berserk-test/1-101");
  assert(all[1].url == RSITE + "/manga/berserk-test/2.5-103");
  assert(all[2].url == RSITE + "/manga/berserk-test/10-104");
  assert(num(all[2].url) == "10");
  assert(num(all[1].url) == "2.5");

  // Pages: nested arrays flattened, sorted by id, duplicates removed, server-relative URL.
  vector<string> pages;
  assert(remangaParsePages(kPages, pages));
  assert(pages.size() == 3);
  assert(pages[0] == "https://img3.reimg.org/images/9879/a/p1.webp");
  assert(pages[1] == "https://img3.reimg2.org/images/9879/a/p2.webp");
  assert(pages[2] == "https://img3.reimg2.org/images/9879/a/p3.webp");
  assert(!remangaParsePages(kPaidPages, pages) && pages.empty());

  // Language isolation: Russian uses only ReManga and MangaLib; no cross-language fallback.
  assert(ProvidersFor(Lang::Ru) == List({RSITE, MSITE}));
  assert(ProvidersExcept(Lang::Ru, 'R') == List({MSITE}));
  assert(!ProviderAllowed(Lang::Ru, 'K') && !ProviderAllowed(Lang::Ru, 'L'));
  assert(!ProviderAllowed(Lang::En, 'R') && !ProviderAllowed(Lang::Es, 'R'));

  std::cout << "PASS R08D ReManga: URLs, JSON fixtures, chapters/pages, paywall filter, isolation\n";
  return 0;
}
