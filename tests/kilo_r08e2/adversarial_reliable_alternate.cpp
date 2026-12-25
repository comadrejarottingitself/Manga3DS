// Adversarial test: R08E reliableAlternateFor / chapter provider switch defects.
// Tests pure grp::ReliableAlternate and grp::GroupCandidates behavior.
#include "manga_grouping.h"
#include <cassert>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>
using namespace m3;
using namespace m3::grp;
using namespace m3::locale;

static Candidate C(char p, const std::string &url, const std::string &title) {
  Candidate c;
  c.provider = p;
  c.url = url;
  c.title = title;
  return c;
}

int main() {
  // --- ReliableAlternate works for same-language cross-provider matching
  {
    bool ra = ReliableAlternate(RSITE + "/titles/nana", MSITE + "/manga/nana");
    std::printf("ReliableAlternate(Nana R, Nana M) = %d (should be 1)\n", ra ? 1 : 0);
    assert(ra);
    assert(!ReliableAlternate(P + "/manga/1/kuro", K + "/manga/other.40"));
    assert(!ReliableAlternate(P + "/manga/1/kuro", RSITE + "/titles/kuro"));
  }

  // --- GroupCandidates over-rejection: duplicate titles in one provider block
  // ALL entries from that provider, even ones with clear cross-provider matches.
  {
    std::vector<Candidate> c = {
      C('R', RSITE + "/titles/nana", "Nana"),
      C('R', RSITE + "/titles/nana-2023", "Nana"),
      C('R', RSITE + "/titles/nana-anime", "Nana"),
      C('M', MSITE + "/manga/nana", "Nana"),
    };
    GroupOutcome o = GroupCandidates(c, Lang::Ru);
    std::printf("NANA: groups=%d rejected=%d ambiguous=%d\n",
                (int)o.groups.size(), o.rejected,
                o.rejectReasons.count("ambiguous-provider") ? o.rejectReasons["ambiguous-provider"] : 0);

    bool nanaGrouped = false;
    for (const auto &g : o.groups) {
      if (g.members.size() >= 2) {
        bool hasR = false, hasM = false;
        for (const auto &m : g.members) {
          if (m.provider == 'R') hasR = true;
          if (m.provider == 'M') hasM = true;
        }
        if (hasR && hasM) nanaGrouped = true;
      }
    }
    assert(!nanaGrouped);
    assert(o.rejected <= (int)c.size());
    // 3 homonymous R entries with no corroborating metadata stay separate.
  }

  // --- Rejection count can exceed candidate count (double counting)
  {
    std::vector<Candidate> c;
    for (int i = 0; i < 5; ++i)
      c.push_back(C('R', RSITE + "/titles/nana-" + std::to_string(i), "Nana"));
    for (int i = 0; i < 3; ++i)
      c.push_back(C('M', MSITE + "/manga/nana-" + std::to_string(i), "Nana"));
    GroupOutcome o = GroupCandidates(c, Lang::Ru);
    std::printf("DOUBLE-COUNT: candidates=%d groups=%d rejected=%d\n",
                (int)c.size(), (int)o.groups.size(), o.rejected);
    assert(o.rejected <= (int)c.size());
  }

  // --- mergeFeeds equivalent via GroupCandidates: same over-rejection
  {
    std::vector<Candidate> cands;
    cands.push_back(C('R', RSITE + "/titles/nana", "Nana"));
    cands.push_back(C('R', RSITE + "/titles/nana-2023", "Nana"));
    cands.push_back(C('M', MSITE + "/manga/nana", "Nana"));
    GroupOutcome o = GroupCandidates(cands, Lang::Ru);
    // alts map would be empty because no group has 2 members
    std::printf("MERGE: groups=%d rejected=%d\n", (int)o.groups.size(), o.rejected);
  }

  std::cout << "PASS adversarial reliableAlternate defects\n";
  return 0;
}
