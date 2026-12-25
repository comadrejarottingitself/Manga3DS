// R08E unified search state machine fixtures.
#include "manga_search_unified.h"
#include <cassert>
#include <iostream>
#include <string>
#include <vector>
using namespace m3;
using namespace m3::suni;

static Item mk(char p, const std::string &url, const std::string &title,
              const std::string &cover = "") {
  Item it;
  it.provider = p;
  it.url = url;
  it.title = title;
  it.cover = cover;
  return it;
}

int main() {
  // Provider plan follows selected content language only.
  auto en = PlanFor(locale::Lang::En);
  assert(en.size() == 2 && en[0].provider == 'P' && en[1].provider == 'K');
  auto es = PlanFor(locale::Lang::Es);
  assert(es.size() == 2 && es[0].provider == 'L' && es[1].provider == 'I');
  auto ru = PlanFor(locale::Lang::Ru);
  assert(ru.size() == 2 && ru[0].provider == 'R' && ru[1].provider == 'M');

  UnifiedSearch s;
  uint64_t now = 1000;
  uint32_t gen = s.Begin(locale::Lang::En, "chainsaw", now);
  assert(gen != 0 && s.Active() && !s.Finished());
  assert(s.IsPending('P') && s.IsPending('K'));

  // First provider results arrive: progressive list appears.
  Update u;
  u.kind = Update::Results;
  u.provider = 'P';
  u.generation = gen;
  u.latencyMs = 300;
  u.items = {mk('P', P + "/manga/1/chainsaw-man", "Chainsaw Man", "https://img/p.jpg"),
             mk('P', P + "/manga/2/other", "Other Work")};
  std::vector<Change> ch;
  assert(s.Apply(u, now + 320, &ch));
  assert(s.Entries().size() == 2);
  assert(ch.size() == 2 && ch[0].kind == Change::Added);
  assert(s.GetMetrics().ttfrMs == 320);
  const std::string firstId = s.Entries()[0].id;
  const std::string firstCover = s.Entries()[0].cover;
  // Cover claimed once.
  assert(s.ClaimCover(const_cast<Entry &>(s.Entries()[0])) == firstCover);
  assert(s.ClaimCover(const_cast<Entry &>(s.Entries()[0])).empty());
  int anchor = 0; // user selected first entry

  // Second provider arrives with an equivalent work and its own cover.
  Update u2;
  u2.kind = Update::Results;
  u2.provider = 'K';
  u2.generation = gen;
  u2.latencyMs = 700;
  u2.items = {mk('K', K + "/manga/chainsaw-man.55", "Chainsaw Man", "https://img/k.jpg"),
              mk('K', K + "/manga/only-k.9", "Only Katana")};
  assert(s.Apply(u2, now + 900, &ch));
  // Merged entry keeps id, cover and selection; second provider adds one row.
  assert(s.Entries().size() == 3);
  bool foundMerged = false;
  for (size_t i = 0; i < s.Entries().size(); ++i) {
    const Entry &e = s.Entries()[i];
    if (e.id == firstId) {
      foundMerged = true;
      assert(e.refs.size() == 2);
      assert(e.cover == firstCover);
      assert(e.coverClaimed);
    }
  }
  assert(foundMerged);
  int resolved = UnifiedSearch::ResolveAnchor(s.Entries(), firstId, anchor);
  assert(resolved == 0 && anchor == 0); // selection position preserved
  // A second provider cover is not requested again (saved download count).
  assert(s.GetMetrics().coverDownloadsSaved >= 1);
  // Existing entry was updated, not duplicated.
  bool updated = false;
  for (const auto &c : ch)
    if (c.id == firstId && c.kind == Change::Updated) updated = true;
  assert(updated);
  // Cover claim for merged entry returns nothing: already claimed.
  for (const auto &ce : s.Entries()) {
    Entry e = ce;
    if (e.id == firstId) assert(s.ClaimCover(e).empty());
  }

  // Done marks finish only when both providers finish.
  Update d1; d1.kind = Update::Done; d1.provider = 'P'; d1.generation = gen;
  assert(s.Apply(d1, now + 950));
  assert(!s.Finished() && s.Active());
  Update d2; d2.kind = Update::Done; d2.provider = 'K'; d2.generation = gen; d2.latencyMs = 700;
  assert(s.Apply(d2, now + 1000));
  assert(s.Finished() && !s.Active());
  assert(s.GetMetrics().totalMs == 1000);
  assert(s.GetMetrics().providerMs.at('P') == 300);
  assert(s.GetMetrics().providerMs.at('K') == 700);

  // Stale response from an old generation never contaminates a new search.
  uint32_t gen2 = s.Begin(locale::Lang::Ru, "berserk", now + 2000);
  assert(gen2 != gen);
  Update stale;
  stale.kind = Update::Results;
  stale.provider = 'K'; // not even a provider of Russian content
  stale.generation = gen;
  stale.items = {mk('K', K + "/manga/stale.1", "Stale")};
  assert(!s.Apply(stale, now + 2100));
  assert(s.Entries().empty());
  assert(s.GetMetrics().staleDropped == 1);
  Update outOfOrder;
  outOfOrder.kind = Update::Results;
  outOfOrder.provider = 'K';
  outOfOrder.generation = gen2;
  outOfOrder.items = {mk('K', K + "/manga/wronglang.1", "Wrong language")};
  assert(!s.Apply(outOfOrder, now + 2200));
  assert(s.Entries().empty());

  // One provider fails: the other still delivers results.
  Update ruR;
  ruR.kind = Update::Results;
  ruR.provider = 'R';
  ruR.generation = gen2;
  ruR.latencyMs = 250;
  ruR.items = {mk('R', RSITE + "/titles/berserk-test", "\u0411\u0435\u0440\u0441\u0435\u0440\u043a")};
  assert(s.Apply(ruR, now + 2300));
  Update failM;
  failM.kind = Update::Failed;
  failM.provider = 'M';
  failM.generation = gen2;
  failM.latencyMs = 900;
  failM.error = "timeout";
  assert(s.Apply(failM, now + 2500));
  assert(s.Entries().size() == 1 &&
         s.Entries()[0].items[0].url == RSITE + "/titles/berserk-test");
  assert(s.GetMetrics().providerError.at('M') == "timeout");
  Update doneR; doneR.kind = Update::Done; doneR.provider = 'R'; doneR.generation = gen2;
  assert(s.Apply(doneR, now + 2550));
  assert(s.Finished());

  // Late responses after finish are dropped (out-of-order safety).
  Update late = ruR;
  late.kind = Update::Results;
  late.items = {mk('M', MSITE + "/manga/late", "Late")};
  late.provider = 'M';
  assert(!s.Apply(late, now + 2600));
  assert(s.Entries().size() == 1);

  // Cancellation closes the active generation; old updates dropped.
  uint32_t gen3 = s.Begin(locale::Lang::Es, "el nino", now + 3000);
  assert(s.Active());
  assert(s.Cancel(now + 3010));
  assert(s.Cancelled() && !s.Active());
  Update afterCancel;
  afterCancel.kind = Update::Results;
  afterCancel.provider = 'L';
  afterCancel.generation = gen3;
  afterCancel.items = {mk('L', L + "/manga/123456/el-nino", "El nino")};
  assert(!s.Apply(afterCancel, now + 3020));
  assert(s.Entries().empty());
  assert(s.GetMetrics().cancellations >= 1);

  // Spanish pair merges progressivamente with accent normalization.
  uint32_t gen4 = s.Begin(locale::Lang::Es, "el nino", now + 4000);
  Update esL;
  esL.kind = Update::Results; esL.provider = 'L'; esL.generation = gen4; esL.latencyMs = 100;
  esL.items = {mk('L', L + "/manga/123456/el-nino", "El ni\u00f1o", "https://img/l.jpg")};
  assert(s.Apply(esL, now + 4100));
  Update esI;
  esI.kind = Update::Results; esI.provider = 'I'; esI.generation = gen4; esI.latencyMs = 400;
  esI.items = {mk('I', I + "/ver/manga/el-nino/abcdefghijklmnopqrstuvwxyz", "El nino")};
  assert(s.Apply(esI, now + 4500));
  assert(s.Entries().size() == 1 && s.Entries()[0].refs.size() == 2);
  // Ambiguous duplicates from one provider are never auto-grouped.
  uint32_t gen5 = s.Begin(locale::Lang::Es, "amb", now + 5000);
  Update amb;
  amb.kind = Update::Results; amb.provider = 'L'; amb.generation = gen5;
  amb.items = {mk('L', L + "/manga/123456/amb", "Amb"),
               mk('L', L + "/manga/654321/amb2", "Amb")};
  assert(s.Apply(amb, now + 5100));
  Update ambI;
  ambI.kind = Update::Results; ambI.provider = 'I'; ambI.generation = gen5;
  ambI.items = {mk('I', I + "/ver/manga/amb/abcdefghijklmnopqrstuvwxyz", "Amb")};
  assert(s.Apply(ambI, now + 5200));
  assert(s.Entries().size() == 3);
  assert(s.GetMetrics().rejectReasons.at("ambiguous-provider") >= 1);

  // Results beyond 30 per provider are bounded.
  uint32_t gen6 = s.Begin(locale::Lang::En, "many", now + 6000);
  Update many;
  many.kind = Update::Results; many.provider = 'P'; many.generation = gen6;
  for (int i = 0; i < 45; ++i)
    many.items.push_back(mk('P', P + "/manga/" + std::to_string(i) + "/t" + std::to_string(i),
                           "T" + std::to_string(i)));
  assert(s.Apply(many, now + 6100));
  assert(s.Entries().size() == 30);

  std::cout << "PASS r08e unified search (progressive, merge, stale, cancel, errors)\n";
  return 0;
}
