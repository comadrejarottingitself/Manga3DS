// R08F1-EXP targeted regression and instrumentation verification tests.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

using namespace std;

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
#include "manga_ui_perf.h"

static void TestUiPerf() {
  uiperf::Reset();
  uiperf::SetEnabled(true);
  for (uint32_t i = 1; i <= 100; ++i)
    uiperf::RecordUs(uiperf::kFrameRender, i * 1000u); // 1ms .. 100ms
  auto s = uiperf::Summarize(uiperf::GetState().rings[uiperf::kFrameRender]);
  assert(s.samples == 100);
  assert(s.maxUs == 100000u);
  assert(s.over16 == 84); // 17..100
  assert(s.over33 == 67); // 34..100
  assert(s.over50 == 50); // 51..100
  assert(s.medianUs >= 49000u && s.medianUs <= 51000u);
  assert(s.p95Us >= 94000u && s.p95Us <= 96000u);
  int lines = 0;
  uiperf::DumpSummary([&](const char *) { ++lines; });
  assert(lines == 1);
  uiperf::SetEnabled(false);
  uiperf::RecordUs(uiperf::kFrameRender, 999999u);
  assert(uiperf::GetState().rings[uiperf::kFrameRender].totalCount == 100);
}

static void TestGroupingEdgeCases() {
  // Cyrillic Ё/ё folding & ES accents
  assert(m3::grp::Normalize("Ёжик в тумане") == m3::grp::Normalize("ежик в тумане"));
  assert(m3::grp::Normalize("Canción de Acción") == m3::grp::Normalize("cancion de accion"));

  // Homonym collision with corroboration: unique corroborated pair merges, uncorroborated stays separate
  vector<m3::grp::Candidate> cands;
  cands.push_back({'P', P + "/manga/1/nana", "NANA", "", "", "Ai Yazawa", "", "2000", "", "", ""});
  cands.push_back({'K', K + "/manga/nana.1", "NANA", "", "", "Ai Yazawa", "", "2000", "", "", ""});
  cands.push_back({'P', P + "/manga/2/nana", "NANA", "", "", "Other", "", "2010", "", "", ""});
  auto out = m3::grp::GroupCandidates(cands, m3::locale::Lang::En);
  assert(out.groups.size() == 2);
  assert(out.rejected <= (int)cands.size());

  // Language isolation: never merge EN and RU even with identical title
  vector<m3::grp::Candidate> mixed;
  mixed.push_back({'P', P + "/manga/1/berserk", "Berserk", "", "", "", "", "", "", "", ""});
  mixed.push_back({'R', RSITE + "/manga/berserk", "Berserk", "", "", "", "", "", "", "", ""});
  auto mOut = m3::grp::GroupCandidates(mixed, m3::locale::Lang::En);
  assert(mOut.groups.size() == 1);
  assert(mOut.rejected == 1);
}

static void TestProgressiveSearchAnchorAndCancel() {
  m3::suni::UnifiedSearch us;
  uint32_t g = us.Begin(m3::locale::Lang::En, "berserk", 100);
  m3::suni::Update u1;
  u1.kind = m3::suni::Update::Results; u1.provider = 'P'; u1.generation = g;
  u1.items = {{'P', P + "/manga/1/berserk", "Berserk", "", P + "/c1.jpg", "", "", "", "", "", "", 0}};
  vector<m3::suni::Change> ch;
  assert(us.Apply(u1, 200, &ch));
  assert(us.Entries().size() == 1);
  string anchor = us.Entries()[0].id;

  m3::suni::Update u2;
  u2.kind = m3::suni::Update::Results; u2.provider = 'K'; u2.generation = g;
  u2.items = {
    {'K', K + "/manga/other.1", "Other", "", K + "/o.jpg", "", "", "", "", "", "", 0},
    {'K', K + "/manga/berserk.2", "Berserk", "", K + "/c2.jpg", "", "", "", "", "", "", 1}
  };
  assert(us.Apply(u2, 300, &ch));
  assert(us.Entries().size() == 2);
  assert(us.Entries()[0].id == anchor);
  assert(us.Entries()[0].refs.size() == 2);

  vector<string> results; map<string,string> alts, covers, fb; int sel = 0;
  m3::suni::SyncGridView(us, results, alts, covers, fb, sel, anchor);
  assert(results.size() == 2);
  assert(sel == 0);
  assert(!covers[P + "/manga/1/berserk"].empty());
  assert(covers[K + "/manga/berserk.2"] == covers[P + "/manga/1/berserk"]);

  assert(us.ClaimAllCovers() >= 1);
  assert(us.Cancel(400));
  m3::suni::Update stale;
  stale.kind = m3::suni::Update::Results; stale.provider = 'K'; stale.generation = g;
  assert(!us.Apply(stale, 500));
  assert(us.GetMetrics().staleDropped >= 1);
}

static void TestFastAlphaBlendExactness() {
  for (int c = 0; c <= 255; c += 17) {
    for (int d = 0; d <= 255; d += 17) {
      for (int a = 0; a <= 255; a += 17) {
        int exact = (c * a + d * (255 - a) + 127) / 255;
        int fast = ((c * a + d * (255 - a) + 128) * 257) >> 16;
        assert(abs(exact - fast) <= 1);
      }
    }
  }
}

int main() {
  TestUiPerf();
  TestGroupingEdgeCases();
  TestProgressiveSearchAnchorAndCancel();
  TestFastAlphaBlendExactness();
  printf("PASS R08F1 targeted regression & instrumentation suite\n");
  return 0;
}
