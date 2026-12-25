// R08E3 identity and shared-progress policy. Real production headers:
// include/manga_shared_progress.h and include/manga_chapters.h.
#include "manga_shared_progress.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
using namespace m3;
using namespace m3::prog;
const char *P = "https://mangapill.com";
const char *K = "https://mangakatana.com";

static Record rec(const string &work, const string &chapter, char provider,
                  int page, int count, unsigned long long stamp,
                  const string &file = "Online - x") {
  Record r;
  r.workKey = work;
  r.chapterUrl = chapter;
  r.provider = provider;
  r.file = file;
  r.page = page;
  r.count = count;
  r.stamp = stamp;
  r.evidence = "test";
  return r;
}

int main() {
  const string cp = "https://mangapill.com/chapters/1-1/berserk-chapter-1";
  const string ck = "https://mangakatana.com/manga/berserk.1/chapter-1";
  const string ka = "aaaaaaaaaaaaaaaa", kb = "ffffffffffffffff", kc = "cccccccccccccccc";

  // 1. Canonical key is stable when a larger key appears; a smaller key
  //    re-canonicalises the work and the migration moves the records.
  assert(CanonicalKey({ka}) == ka);
  assert(CanonicalKey({ka, kb}) == ka); // discovered later, key unchanged
  const string k0 = "0000000000000000";
  assert(CanonicalKey({ka, k0}) == k0); // smaller key becomes canonical

  // 2. Migration rewrites single and legacy compound keys, merges duplicates
  //    keeping the newest stamp, and keeps other providers' records.
  std::vector<Record> v;
  v.push_back(rec(kc, cp, 'P', 3, 40, 100));                 // pre-pairing single key
  v.push_back(rec(LegacyPairKey(ka, kc), cp, 'P', 5, 40, 200)); // R08E2 compound
  v.push_back(rec(kb, ck, 'K', 7, 41, 150, "Online - y"));    // other provider
  std::map<string, string> canon;
  canon[kc] = ka;
  canon[LegacyPairKey(ka, kc)] = ka;
  canon[kb] = ka;
  const size_t moved = MigrateWorkKeys(v, canon);
  assert(moved > 0);
  size_t total = 0, pRows = 0;
  unsigned long long pStamp = 0;
  for (const auto &r : v) {
    assert(r.workKey == ka);
    ++total;
    if (r.provider == 'P') { ++pRows; pStamp = r.stamp; }
  }
  assert(total == 2);   // duplicate provider rows merged, K kept
  assert(pRows == 1);   // one P row
  assert(pStamp == 200); // newest wins

  // 3. Lookup accepts every candidate key so pre-pairing progress is found.
  std::vector<Record> recs;
  recs.push_back(rec(kc, cp, 'P', 9, 40, 500)); // written before pairing
  recs.push_back(rec(LegacyPairKey(ka, kc), ck, 'K', 4, 41, 400));
  std::vector<string> candidates = {ka, kc, LegacyPairKey(ka, kc), kb};
  Lookup found = FindLatest(recs, candidates, chap::Parse(cp));
  assert(found.found && !found.ambiguous);
  assert(found.rec.page == 9);
  // Canonical alone would have hidden the older record: the candidates list
  // is what keeps progress reachable after a late discovery.
  assert(FindLatest(recs, ka, chap::Parse(cp)).found == false);

  // 4. Equal stamp with different providers is ambiguous, never a silent pick.
  std::vector<Record> tie;
  tie.push_back(rec(ka, cp, 'P', 9, 40, 700, "Online - a"));
  tie.push_back(rec(ka, cp, 'K', 9, 40, 700, "Online - a")); // provider P vs K
  Lookup t = FindLatest(tie, ka, chap::Parse(cp));
  assert(!t.found && t.ambiguous);

  // 5. Decide: unknown local age never loses the local bookmark.
  Record sh = rec(ka, cp, 'P', 7, 57, 900);
  Choice c = Decide(20, 57, 0, true, sh);
  assert(!c.valid && c.conflict);
  assert(c.source == "conflict-unknown-age");
  Choice c2 = Decide(-1, 0, 0, true, sh); // no local bookmark at all
  assert(c2.valid && c2.fromShared && c2.page == 7);
  Choice c3 = Decide(20, 57, 800, true, sh); // known local stamp: shared newer
  assert(c3.valid && c3.fromShared && c3.page == 7);
  Choice c4 = Decide(20, 57, 950, true, sh); // local newer
  assert(c4.valid && !c4.fromShared && c4.page == 20);

  // 6. No silent loss at the old 600-record limit (599/600/601/1000/3000).
  for (size_t limit : {size_t(599), size_t(600), size_t(601), size_t(1000), size_t(3000)}) {
    std::vector<Record> many;
    for (size_t i = 0; i < limit; ++i) {
      char prov = (i % 2) ? 'K' : 'P';
      const string url = "https://mangapill.com/chapters/" + std::to_string(i) +
                         "-1/series-chapter-" + std::to_string(i + 1);
      many.push_back(rec("w" + std::to_string(i % 700), url, prov, 1, 10,
                         (unsigned long long)(i + 1)));
    }
    const size_t before = many.size();
    Upsert(many, rec("w-new", cp, 'P', 1, 10, 999999ULL));
    assert(many.size() == before + 1);
    const string text = Serialize(many);
    std::vector<Record> back;
    std::vector<string> bad;
    assert(Parse(text, back, bad));
    assert(bad.empty());
    assert(back.size() == many.size());
    std::printf("PASS records preserved at %zu (serialized %zu)\n", limit, back.size());
  }

  // 7. Upsert keeps other-provider bookmarks untouched.
  std::vector<Record> keep;
  keep.push_back(rec(ka, cp, 'P', 3, 40, 10));
  keep.push_back(rec(ka, ck, 'K', 8, 41, 20, "Online - k"));
  Upsert(keep, rec(ka, cp, 'P', 4, 40, 30));
  assert(keep.size() == 2);
  assert(keep[0].page == 4);
  assert(keep[1].page == 8);

  std::printf("PASS R08E3 identity/progress policy\n");
  return 0;
}
