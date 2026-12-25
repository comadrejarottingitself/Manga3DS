#include "manga_locale.h"
#include "manga_mangalib.h"
#include <cassert>
#include <iostream>
#include <set>
using namespace m3;
using namespace m3::locale;

static const char *kSearch = R"JSON({"data":[
{"id":4205,"slug":"kuro-no-shoukanshi","slug_url":"4205--kuro-no-shoukanshi","name":"Kuro no Shoukanshi","rus_name":"Чёрный Призыватель","cover":{"default":"https://cover.cdnlibs.org/uploads/cover/kuro/cover/x.jpg","thumbnail":"https://cover.cdnlibs.org/uploads/cover/kuro/cover/x_thumb.jpg"}},
{"id":4206,"slug_url":"4206--listed-only","name":"Listed only","cover":{"md":"https://cover.imglib.info/uploads/cover/listed.jpg"}},
{"id":4207,"slug":"bad/slug","name":"Bad"}],
"meta":{"current_page":1,"has_next_page":true}})JSON";

static const char *kTitle = R"JSON({"data":{"id":4205,"slug":"kuro-no-shoukanshi","slug_url":"4205--kuro-no-shoukanshi","name":"Kuro no Shoukanshi","rus_name":"Чёрный Призыватель","summary":"<p>Описание &amp; тест.</p>","cover":{"default":"https://cover.cdnlibs.org/uploads/cover/kuro/cover/x.jpg","md":"https://cover.cdnlibs.org/uploads/cover/kuro/cover/x_md.jpg"}}})JSON";

static const char *kChapters = R"JSON({"data":[
{"id":9003,"volume":"1","number":"2","name":"","branches":[]},
{"id":9002,"volume":"1","number":"2","name":"dup","branches":[]},
{"id":9004,"volume":"1","number":"10","name":"","branches":[]},
{"id":9005,"volume":"1","number":"2.5","name":"paid","is_paid":true,"is_bought":false,"branches":[]},
{"id":9001,"volume":"1","number":"1","name":"","branches":[]},
{"id":9006,"volume":"2","number":"1.5","name":"","branches":[]},
{"id":9007,"volume":"1","number":"2.5","name":"bought","is_paid":true,"is_bought":true,"branches":[]}]})JSON";

static const char *kPages = R"JSON({"data":{"id":9001,"model":"chapter","volume":"1","number":"1","slug":9001,
"pages":[
 {"id":12,"slug":2,"image":"p2.webp","url":"//manga/kuro-no-shoukanshi/chapters/9001/p2.webp"},
 {"id":11,"slug":1,"image":"p1.webp","url":"//manga/kuro-no-shoukanshi/chapters/9001/p1.webp"},
 {"id":13,"slug":3,"image":"p3.webp","url":"https://cover.cdnlibs.org/external/p3.webp"}
]}})JSON";

static const char *kPaidPages = R"JSON({"data":{"id":9005,"is_paid":true,"is_bought":false,
"pages":[{"id":1,"slug":1,"url":"//manga/kuro-no-shoukanshi/chapters/9005/p1.webp"}]}})JSON";

int main() {
  // Provider identity, canonical URLs and API rewrites.
  assert(providerOf(MAPI + "/api/manga/kuro-no-shoukanshi") == 'M');
  assert(providerOf(MSITE + "/manga/kuro-no-shoukanshi") == 'M');
  assert(providerOf("https://img3.cdnlibs.org/manga/kuro/x.webp") == 'M');
  assert(providerOf("https://cover.cdnlibs.org/uploads/cover/kuro/x.jpg") == 'M');
  assert(providerOf("https://cover.imglib.info/uploads/cover/kuro/x.jpg") == 'M');
  assert(base(MSITE + "/manga/kuro-no-shoukanshi") == MSITE);
  assert(providerLabel(MSITE + "/manga/kuro-no-shoukanshi") == "MangaLib");
  assert(providerLang(MSITE + "/manga/kuro-no-shoukanshi") == "RU");
  const string parent = mangaLibSeriesUrl("kuro-no-shoukanshi");
  assert(parent == MSITE + "/manga/kuro-no-shoukanshi");
  assert(series(parent, base(parent)));
  assert(!series(parent + "/1-1", base(parent)));
  assert(!series(MSITE + "/manga/bad/slug", base(parent)));
  assert(seriesIdSlug(parent) == "kuro-no-shoukanshi");
  const string chap = mangaLibChapterUrl("kuro-no-shoukanshi", "1", "52.5");
  assert(chap == MSITE + "/manga/kuro-no-shoukanshi/1-52.5");
  assert(chapterOf(chap, parent));
  assert(!chapterOf(mangaLibChapterUrl("other", "1", "1"), parent));
  assert(!chapterOf(MSITE + "/manga/kuro-no-shoukanshi/1-", parent));
  assert(!chapterOf(MSITE + "/manga/kuro-no-shoukanshi/1-x", parent));
  assert(num(chap) == "52.5");
  assert(num(parent) == "kuro-no-shoukanshi");
  assert(mangaLibChapterVolume(chap) == "1");
  assert(mangaLibApiUrl(parent) == MAPI + "/api/manga/kuro-no-shoukanshi");
  assert(mangaLibApiUrl(chap) == MAPI + "/api/manga/kuro-no-shoukanshi/chapter?volume=1&number=52.5");
  assert(providerApiUrl(chap) == mangaLibApiUrl(chap));
  assert(mangaLibApiUrl("https://img3.cdnlibs.org/manga/kuro/x.webp") == "https://img3.cdnlibs.org/manga/kuro/x.webp");
  List direct = links("<a href='" + chap + "'>", base(chap), parent);
  assert(direct.size() == 1 && direct[0] == chap);

  // Search/catalog JSON.
  vector<MangaLibCard> cards;
  assert(mangaLibParseCards(kSearch, cards));
  assert(cards.size() == 2);
  assert(cards[0].url == parent);
  assert(cards[0].cover == "https://cover.cdnlibs.org/uploads/cover/kuro/cover/x.jpg");
  assert(cards[1].url == mangaLibSeriesUrl("listed-only"));
  assert(cards[1].cover == "https://cover.imglib.info/uploads/cover/listed.jpg");

  // Title JSON.
  MangaLibTitleInfo info;
  assert(mangaLibParseTitle(kTitle, info));
  assert(info.slug == "kuro-no-shoukanshi" && info.name == "Чёрный Призыватель");
  assert(info.cover == "https://cover.cdnlibs.org/uploads/cover/kuro/cover/x.jpg");
  assert(info.description == "Описание & тест.");

  // Chapters: dedupe, skip locked, sort by number then volume.
  vector<MangaLibChapter> part;
  bool more = true;
  assert(mangaLibParseChapters(kChapters, "kuro-no-shoukanshi", part, more));
  assert(!more);
  assert(part.size() == 5);
  std::stable_sort(part.begin(), part.end(), mangaLibChapterLess);
  assert(part[0].number == "1" && part[0].volume == "1" && part[0].url == MSITE + "/manga/kuro-no-shoukanshi/1-1");
  assert(part[1].number == "1.5" && part[1].volume == "2");
  assert(part[2].number == "2" && part[2].volume == "1");
  assert(part[3].number == "2.5" && part[3].volume == "1");
  assert(part[4].number == "10" && part[4].volume == "1");
  assert(num(part[4].url) == "10");

  // Pages: ordered by slug, relative //manga URLs go to the image CDN, locked rejected.
  vector<string> pages;
  assert(mangaLibParsePages(kPages, "kuro-no-shoukanshi", pages));
  assert(pages.size() == 3);
  assert(pages[0] == "https://img3.cdnlibs.org/manga/kuro-no-shoukanshi/chapters/9001/p1.webp");
  assert(pages[1] == "https://img3.cdnlibs.org/manga/kuro-no-shoukanshi/chapters/9001/p2.webp");
  assert(pages[2] == "https://cover.cdnlibs.org/external/p3.webp");
  assert(!mangaLibParsePages(kPaidPages, "kuro-no-shoukanshi", pages) && pages.empty());
  long long lockedId = 0;
  assert(mangaLibChapterLocked(kPaidPages, lockedId) && lockedId == 9005);

  // Language isolation: Russian has two providers, all others exclude both.
  assert(ProvidersFor(Lang::Ru) == List({RSITE, MSITE}));
  assert(ProvidersExcept(Lang::Ru, 'R') == List({MSITE}));
  assert(ProvidersExcept(Lang::Ru, 'M') == List({RSITE}));
  assert(ProviderAllowed(Lang::Ru, 'R') && ProviderAllowed(Lang::Ru, 'M'));
  assert(!ProviderAllowed(Lang::En, 'M') && !ProviderAllowed(Lang::Es, 'M'));
  assert(!ProviderAllowed(Lang::Ru, 'K') && !ProviderAllowed(Lang::Ru, 'L') && !ProviderAllowed(Lang::Ru, 'I'));
  assert(ProviderLang('M') == Lang::Ru);
  assert(ParsePref(List({"m"}), Lang::Ru) == 'M');
  assert(ParsePref(List({"M"}), Lang::En) == 'A');
  List raw = {string(MSITE) + "/manga/kuro-no-shoukanshi", RSITE + "/titles/kuro", std::string(K) + "/manga/x.1", "local.cbz"};
  assert(FilterContentUrls(raw, Lang::Ru) == List({raw[0], raw[1], "local.cbz"}));
  assert(FilterContentUrls(raw, Lang::En) == List({raw[2], "local.cbz"}));

  std::cout << "PASS R08D MangaLib: URLs, JSON fixtures, pages, paywall filter, isolation\n";
  return 0;
}
