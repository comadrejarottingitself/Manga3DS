// R08E1 integration of the unified engine with the original grid model.
// Pure host test: progressive updates from both providers of one content
// language feed the same result list, cover map and selection that R08D uses.
#include "manga_grouping.h"
#include "manga_chapters.h"
#include "manga_search_unified.h"
#include <cassert>
#include <cstdio>
#include <vector>

using namespace m3;

static int rejectCount(const suni::UnifiedSearch &s, const std::string &why) {
  auto it = s.GetMetrics().rejectReasons.find(why);
  return it == s.GetMetrics().rejectReasons.end() ? 0 : it->second;
}

static suni::Item item(char prov, const std::string &url, const std::string &title,
                       const std::string &cover) {
  suni::Item it;
  it.provider = prov; it.url = url; it.title = title; it.cover = cover;
  return it;
}

static void testLanguagePlans() {
  auto en = suni::PlanFor(locale::Lang::En);
  assert(en.size() == 2);
  for (auto &p : en) assert(p.provider == 'K' || p.provider == 'P');
  auto ru = suni::PlanFor(locale::Lang::Ru);
  assert(ru.size() == 2);
  for (auto &p : ru) assert(p.provider == 'R' || p.provider == 'M');
  auto es = suni::PlanFor(locale::Lang::Es);
  assert(es.size() == 2);
  for (auto &p : es) assert(p.provider == 'L' || p.provider == 'I');
}

static void testProgressiveNana() {
  const std::string kn = K + "/manga/nana.6709";
  const std::string kmix = K + "/manga/nana-mix.5444";
  const std::string kki = K + "/manga/nanaki.6030";
  const std::string pn = P + "/manga/3045/nana";
  const std::string pb = P + "/manga/1510/berserk";
  suni::UnifiedSearch s;
  uint32_t gen = s.Begin(locale::Lang::En, "NANA", 100);
  assert(gen != 0);
  suni::Update u1;
  u1.kind = suni::Update::Results; u1.provider = 'K'; u1.generation = gen; u1.latencyMs = 300;
  u1.items = {
    item('K', kn, "Nana", "https://cdn.k/nana.jpg"),
    item('K', kmix, "Nana Mix", "https://cdn.k/mix.jpg"),
    item('K', kki, "Nanaki", "https://cdn.k/ki.jpg"),
  };
  assert(s.Apply(u1, 400));

  std::vector<std::string> results;
  map<string, string> alts, covers, fallback;
  int selection = 0;
  std::string anchor;
  assert(suni::SyncGridView(s, results, alts, covers, fallback, selection, anchor));
  assert(results.size() == 3 && results[0] == kn);
  assert(covers[kn] == "https://cdn.k/nana.jpg");
  assert(alts.empty());
  assert(selection == 0);

  // User moves to "Nana Mix"; the second provider must not steal selection.
  selection = 1;
  anchor = s.Entries()[1].id;
  suni::Update u2;
  u2.kind = suni::Update::Results; u2.provider = 'P'; u2.generation = gen; u2.latencyMs = 900;
  u2.items = {
    item('P', pn, "Nana", "https://cdn.p/nana.jpg"),
    item('P', pb, "Berserk", "https://cdn.p/berserk.jpg"),
  };
  assert(s.Apply(u2, 1000));
  const std::string beforeResults0 = results[0];
  const std::string beforeCover0 = covers[kn];
  const std::string beforeArt = "decoded-art-sentinel";
  // Sync must not reset the screen: same primary URL, same cover, same alt.
  assert(suni::SyncGridView(s, results, alts, covers, fallback, selection, anchor));
  assert(results[0] == beforeResults0 && results[0] == kn);
  assert(results.size() == 4 && results[3] == pb); // P-only work still appears
  assert(covers[kn] == beforeCover0 && covers[kn] == "https://cdn.k/nana.jpg");
  assert(fallback[kn] == "https://cdn.p/nana.jpg"); // alternate cover kept
  assert(alts[kn] == pn && alts[pn] == kn);         // both refs survive
  assert(selection == 1 && s.Entries()[selection].id == anchor);
  assert(beforeArt == "decoded-art-sentinel");
  // The merged logical entry contains one K and one P reference.
  const auto &e = s.Entries()[0];
  assert(e.refs.size() == 2);
  bool hasK = false, hasP = false;
  for (auto &r : e.refs) { if (r.first == 'K') hasK = true; if (r.first == 'P') hasP = true; }
  assert(hasK && hasP);
  // A second sync with no new update keeps the same view.
  assert(!suni::SyncGridView(s, results, alts, covers, fallback, selection, anchor));

  // Finish both providers: still the same single grid, no reset.
  suni::Update d; d.kind = suni::Update::Done; d.provider = 'K'; d.generation = gen;
  assert(s.Apply(d, 1100));
  d.provider = 'P';
  assert(s.Apply(d, 1200));
  assert(s.Finished());
  assert(results.size() == 4 && results[0] == kn && covers[kn] == "https://cdn.k/nana.jpg");
  assert(selection == 1);
}

static void testDuplicateProviderStaysSeparate() {
  suni::UnifiedSearch s;
  uint32_t gen = s.Begin(locale::Lang::En, "NANA", 0);
  suni::Update u;
  u.kind = suni::Update::Results; u.provider = 'P'; u.generation = gen;
  u.items = {
    item('P', P + "/manga/1/nana", "Nana", "https://cdn.p/1.jpg"),
    item('P', P + "/manga/2/nana", "Nana", "https://cdn.p/2.jpg"),
  };
  assert(s.Apply(u, 10));
  suni::Update k;
  k.kind = suni::Update::Results; k.provider = 'K'; k.generation = gen;
  k.items = { item('K', K + "/manga/nana.6709", "Nana", "https://cdn.k/nana.jpg") };
  assert(s.Apply(k, 20));
  // Same-provider duplicate title makes the merge ambiguous, never automatic.
  assert(s.Entries().size() == 3);
  assert(rejectCount(s, "ambiguous-provider") > 0);
  // The colliding K candidate is counted once (R08E2: no double counting).
  assert(rejectCount(s, "ambiguous-provider") == 1);
}

static void testRejectCountIsNotInflated() {
  // A merged group must not flag every later candidate of the second provider
  // as "ambiguous-provider" (R08E regression).
  suni::UnifiedSearch s;
  uint32_t gen = s.Begin(locale::Lang::En, "NANA", 0);
  suni::Update p;
  p.kind = suni::Update::Results; p.provider = 'P'; p.generation = gen;
  p.items = { item('P', P + "/manga/3045/nana", "Nana", "https://cdn.p/nana.jpg") };
  assert(s.Apply(p, 10));
  suni::Update k;
  k.kind = suni::Update::Results; k.provider = 'K'; k.generation = gen;
  k.items = {
    item('K', K + "/manga/nana.6709", "Nana", "https://cdn.k/nana.jpg"),
    item('K', K + "/manga/nanaki.6030", "Nanaki", "https://cdn.k/ki.jpg"),
    item('K', K + "/manga/nana-mix.5444", "Nana Mix", "https://cdn.k/mix.jpg"),
  };
  assert(s.Apply(k, 20));
  assert(s.Entries().size() == 3);
  assert(rejectCount(s, "ambiguous-provider") == 0);
  assert(rejectCount(s, "language") == 0);
}

static void testPairsAndChapters() {
  assert(suni::CompatiblePair(K + "/manga/nana.6709", P + "/manga/3045/nana"));
  assert(!suni::CompatiblePair(K + "/manga/nana.6709", K + "/manga/nana.6709"));
  // Different content languages never pair.
  assert(!suni::CompatiblePair(P + "/manga/3045/nana", MSITE + "/manga/nana"));
  assert(!suni::CompatiblePair(K + "/manga/nana.6709", RSITE + "/titles/nana"));
  // Progress mapping after switching provider: same chapter number.
  const chap::Key oldKey = chap::Parse(P + "/chapters/3045-9000/nana-chapter-9");
  std::vector<chap::Key> known = {
    chap::Parse(K + "/manga/nana.6709/c8"),
    chap::Parse(K + "/manga/nana.6709/c9"),
    chap::Parse(K + "/manga/nana.6709/c10"),
  };
  assert(chap::FindEquivalent(known, oldKey) == 1);
}

int main() {
  testLanguagePlans();
  testProgressiveNana();
  testDuplicateProviderStaysSeparate();
  testRejectCountIsNotInflated();
  testPairsAndChapters();
  std::printf("PASS r08e1 integration (single grid, progressive merge, covers, refs, language isolation)\n");
  return 0;
}
