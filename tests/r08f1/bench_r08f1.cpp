// Reproducible host benchmark for R08E2 vs R08F1-EXP.
// Compiles against either ../R08E2/include or ./include with -I<dir>.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <string>
#include <vector>

using namespace std;

// Minimal stubs required by manga_unified.h / manga_grouping.h / manga_search_unified.h.
inline bool starts(const string &s, const string &p) { return s.rfind(p, 0) == 0; }
inline string withoutSlash(string s) {
  while (!s.empty() && s.back() == '/') s.pop_back();
  return s;
}
inline string last(const string &s) {
  size_t p = s.rfind('/');
  return p == string::npos ? s : s.substr(p + 1);
}
inline string seriesIdSlug(const string &u) {
  string s = withoutSlash(u);
  size_t p = s.rfind('/');
  return p == string::npos ? s : s.substr(p + 1);
}
const string P = "https://mangapill.com";
const string K = "https://mangakatana.com";
const string L = "https://leercapitulo.co";
const string I = "https://inmanga.com";
const string RSITE = "https://remanga.org";
const string MSITE = "https://mangalib.me";
inline string base(const string &u) {
  if (starts(u, P)) return P;
  if (starts(u, K)) return K;
  if (starts(u, L)) return L;
  if (starts(u, I)) return I;
  if (starts(u, RSITE)) return RSITE;
  if (starts(u, MSITE)) return MSITE;
  return "";
}
inline char providerOf(const string &u) {
  if (starts(u, P)) return 'P';
  if (starts(u, K)) return 'K';
  if (starts(u, L)) return 'L';
  if (starts(u, I)) return 'I';
  if (starts(u, RSITE)) return 'R';
  if (starts(u, MSITE)) return 'M';
  return 0;
}
inline string providerLabel(const string &u) {
  char p = providerOf(u);
  return p == 'P' ? "MangaPill" : p == 'K' ? "MangaKatana" : p == 'L' ? "LeerCapitulo"
       : p == 'I' ? "InManga" : p == 'R' ? "ReManga" : p == 'M' ? "MangaLib" : "?";
}
inline bool series(const string &u, const string &b) {
  if (b.empty() || !starts(u, b)) return false;
  return u.size() > b.size() + 3;
}

#include "manga_locale.h"
#include "manga_unified.h"
#include "manga_grouping.h"
#include "manga_search_unified.h"

using Clock = chrono::steady_clock;

static double MeasureUs(int reps, const function<void()> &fn, double *medianOut = nullptr) {
  vector<double> times;
  times.reserve(reps);
  for (int i = 0; i < reps; ++i) {
    auto t0 = Clock::now();
    fn();
    auto t1 = Clock::now();
    times.push_back(chrono::duration<double, micro>(t1 - t0).count());
  }
  sort(times.begin(), times.end());
  double med = times[reps / 2];
  if (medianOut) *medianOut = med;
  return med;
}

static vector<m3::grp::Candidate> MakeCandidates(int n, bool withPairs, bool homonyms, m3::locale::Lang lang) {
  vector<m3::grp::Candidate> out;
  out.reserve(n);
  const auto bases = m3::locale::ProvidersFor(lang);
  char p0 = providerOf(bases[0]), p1 = providerOf(bases[1]);
  string b0 = bases[0], b1 = bases[1];
  for (int i = 0; i < n; ++i) {
    int id = withPairs ? (i / 2) : i;
    bool second = withPairs && (i % 2 == 1);
    m3::grp::Candidate c;
    c.provider = second ? p1 : p0;
    string b = second ? b1 : b0;
    if (homonyms && (i % 10 < 4)) {
      c.title = "NANA";
      c.author = "Author " + to_string(i % 2);
      c.year = to_string(2000 + (i % 2));
    } else if (lang == m3::locale::Lang::Ru) {
      c.title = "Берсерк Том " + to_string(id) + " Ёлка";
    } else if (lang == m3::locale::Lang::Es) {
      c.title = "Canción de Acción " + to_string(id);
    } else {
      c.title = "Example Series Title " + to_string(id);
    }
    c.url = b + "/manga/series-" + to_string(i);
    c.cover = b + "/img/" + to_string(i) + ".jpg";
    out.push_back(c);
  }
  return out;
}

static vector<m3::suni::Item> MakeItems(int n, char prov, const string &b) {
  vector<m3::suni::Item> out;
  out.reserve(n);
  for (int i = 0; i < n; ++i) {
    m3::suni::Item it;
    it.provider = prov;
    it.url = b + "/manga/item-" + to_string(i);
    it.title = "Progressive Title " + to_string(i % max(1, n / 2 + 1));
    it.cover = b + "/cover/" + to_string(i) + ".jpg";
    it.year = to_string(2015 + (i % 10));
    out.push_back(it);
  }
  return out;
}

int main(int argc, char **argv) {
  const char *label = argc > 1 ? argv[1] : "build";
  printf("=== R08F1 BENCHMARK (%s) ===\n", label);

  const int sizes[] = {10, 30, 100, 300, 600, 1000, 3000};
  volatile size_t sink = 0;

  for (int n : sizes) {
    auto candsPairs = MakeCandidates(n, true, false, m3::locale::Lang::En);
    auto candsHom = MakeCandidates(n, true, true, m3::locale::Lang::En);
    auto candsRu = MakeCandidates(n, true, false, m3::locale::Lang::Ru);
    int reps = n <= 100 ? 50 : n <= 600 ? 15 : n <= 1000 ? 7 : 3;
    double medPairs = MeasureUs(reps, [&]() {
      auto o = m3::grp::GroupCandidates(candsPairs, m3::locale::Lang::En);
      sink += o.groups.size();
    });
    double medHom = MeasureUs(reps, [&]() {
      auto o = m3::grp::GroupCandidates(candsHom, m3::locale::Lang::En);
      sink += o.groups.size();
    });
    double medRu = MeasureUs(reps, [&]() {
      auto o = m3::grp::GroupCandidates(candsRu, m3::locale::Lang::Ru);
      sink += o.groups.size();
    });
    printf("GroupCandidates pairs    N=%-4d reps=%-2d med_us=%10.1f\n", n, reps, medPairs);
    printf("GroupCandidates homonyms N=%-4d reps=%-2d med_us=%10.1f\n", n, reps, medHom);
    printf("GroupCandidates ru_cyr   N=%-4d reps=%-2d med_us=%10.1f\n", n, reps, medRu);
  }

  // Progressive 2-provider arrival (UnifiedSearch::Apply + Rebuild + SyncGridView)
  {
    auto pItems = MakeItems(30, 'P', P);
    auto kItems = MakeItems(30, 'K', K);
    double med = MeasureUs(200, [&]() {
      m3::suni::UnifiedSearch us;
      uint32_t g = us.Begin(m3::locale::Lang::En, "title", 1000);
      m3::suni::Update u1;
      u1.kind = m3::suni::Update::Results; u1.provider = 'P'; u1.generation = g;
      u1.items = pItems; u1.latencyMs = 400;
      vector<m3::suni::Change> ch;
      us.Apply(u1, 1400, &ch);
      vector<string> results; map<string,string> alts, covers, fb; int sel = 0;
      m3::suni::SyncGridView(us, results, alts, covers, fb, sel, "");
      m3::suni::Update u2;
      u2.kind = m3::suni::Update::Results; u2.provider = 'K'; u2.generation = g;
      u2.items = kItems; u2.latencyMs = 900;
      us.Apply(u2, 1900, &ch);
      m3::suni::SyncGridView(us, results, alts, covers, fb, sel, us.Entries().empty() ? "" : us.Entries()[0].id);
      sink += results.size();
    });
    printf("ProgressiveSearch(30+30) reps=200 med_us=%10.1f\n", med);
  }

  // Repeated Normalize on mixed ES/EN/RU strings
  {
    vector<string> titles = {
      "Canción de Acción: Segunda Temporada",
      "Берсерк — Ёжик в тумане!",
      "Example Manga Title (Remake)",
      "One Piece - Chapter 1000 Special"
    };
    double med = MeasureUs(500, [&]() {
      size_t acc = 0;
      for (int i = 0; i < 100; ++i)
        acc += m3::grp::Normalize(titles[i % titles.size()]).size();
      sink += acc;
    });
    printf("Normalize(400 calls)     reps=500 med_us=%10.1f\n", med);
  }

  // Cancellation + stale drop
  {
    auto pItems = MakeItems(30, 'P', P);
    double med = MeasureUs(500, [&]() {
      m3::suni::UnifiedSearch us;
      uint32_t g = us.Begin(m3::locale::Lang::En, "x", 1000);
      us.Cancel(1050);
      m3::suni::Update u;
      u.kind = m3::suni::Update::Results; u.provider = 'P'; u.generation = g;
      u.items = pItems;
      sink += us.Apply(u, 1100) ? 1 : 0;
    });
    printf("CancelAndDropStale(30)   reps=500 med_us=%10.1f\n", med);
  }

  return sink == 0 ? 0 : 0;
}
