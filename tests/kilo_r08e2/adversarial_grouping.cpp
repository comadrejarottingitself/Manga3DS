// Adversarial test: R08E grouping defects exposed by real hardware (NANA case).
// Tests that GroupCandidates over-rejects with ambiguous-provider when a provider
// returns duplicate titles, preventing cross-provider grouping even when there
// is a clear 1:1 match between providers.
#include "manga_grouping.h"
#include <cassert>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>
using namespace m3;
using namespace m3::grp;
using namespace m3::locale;

static Candidate C(char p, const std::string &url, const std::string &title,
                   const std::string &author = "") {
  Candidate c;
  c.provider = p;
  c.url = url;
  c.title = title;
  c.author = author;
  return c;
}

int main() {
  // --- NANA scenario: ReManga returns 3 entries titled "Nana" (one is the
  // real match, others are variants). MangaLib returns 1 entry "Nana".
  // Because titleCount["R\x1fnana"] == 3 > 1, ALL ReManga Nana entries are
  // rejected as ambiguous-provider, including the one that matches MangaLib.
  {
    std::vector<Candidate> c = {
      C('R', RSITE + "/titles/nana", "Nana"),
      C('R', RSITE + "/titles/nana-2023", "Nana"),      // duplicate title in R
      C('R', RSITE + "/titles/nana-anime", "Nana"),     // duplicate title in R
      C('M', MSITE + "/manga/nana", "Nana"),            // single match in M
    };
    GroupOutcome o = GroupCandidates(c, Lang::Ru);
    // EXPECTED (correct): 2 groups - {R nana, M nana} grouped, {R nana-2023},
    // {R nana-anime} as singletons (these have duplicate titles too, but they
    // could still match M nana if titles were normalized differently).
    // ACTUAL (defective): because titleCount > 1, the matching is broken.
    std::printf("NANA: groups=%d rejected=%d ambiguous=%d\n",
                (int)o.groups.size(), o.rejected,
                o.rejectReasons.count("ambiguous-provider") ? o.rejectReasons["ambiguous-provider"] : 0);

    // Defect: ReManga Nana entries cannot be grouped with MangaLib Nana
    // because titleCount["R\x1fnana"] > 1 blocks ALL of them.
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
    // R08E2: 3 homonyms in R with no corroborating metadata against one M
    // entry stay ungrouped (precision first); the metric counts each
    // candidate once and never exceeds candidates.
    assert(!nanaGrouped);
    assert(o.rejected <= (int)c.size());
    std::printf("OK R08E2: ambiguous homonyms stay separate; rejected<=candidates\n");
  }

  // --- Duplicate titles within one provider should not block all entries
  // from grouping if one entry has a unique match in another provider.
  {
    std::vector<Candidate> c = {
      C('P', P + "/manga/1/berserk", "Berserk", "Kentaro Miura"),
      C('P', P + "/manga/2/berserk", "Berserk", "Kentaro Miura"), // dup in P
      C('K', K + "/manga/berserk.1", "Berserk", "Kentaro Miura"),
    };
    GroupOutcome o = GroupCandidates(c, Lang::En);
    // Both P entries have titleCount > 1, so the K entry can't match either.
    // Defect: Berserk should group P+K but can't because P has duplicates.
    bool berserkGrouped = false;
    for (const auto &g : o.groups) {
      if (g.members.size() >= 2) {
        bool hasP = false, hasK = false;
        for (const auto &m : g.members) {
          if (m.provider == 'P') hasP = true;
          if (m.provider == 'K') hasK = true;
        }
        if (hasP && hasK) berserkGrouped = true;
      }
    }
    // Two identical P entries (same title+author) are indistinguishable:
    // never merge one arbitrarily with K.
    assert(!berserkGrouped);
    assert(o.rejected <= (int)c.size());
    std::printf("OK R08E2 BERSERK homonyms: groups=%d rejected=%d\n", (int)o.groups.size(), o.rejected);
  }

  // --- Rejection count can exceed candidate count (double counting)
  {
    std::vector<Candidate> c;
    // 3 providers entries with duplicate titles
    for (int i = 0; i < 5; ++i)
      c.push_back(C('R', RSITE + "/titles/nana-" + std::to_string(i), "Nana"));
    for (int i = 0; i < 3; ++i)
      c.push_back(C('M', MSITE + "/manga/nana-" + std::to_string(i), "Nana"));
    GroupOutcome o = GroupCandidates(c, Lang::Ru);
    std::printf("DOUBLE-COUNT: candidates=%d groups=%d rejected=%d (rejected > candidates indicates double counting)\n",
                (int)c.size(), (int)o.groups.size(), o.rejected);
    assert(o.rejected <= (int)c.size());
    std::printf("OK R08E2: rejected count %d <= candidates %d\n", o.rejected, (int)c.size());
  }

  // --- ReliableAlternate should work even when GroupCandidates fails
  {
    // SeriesKey matching should work regardless of grouping outcome
    bool ra = ReliableAlternate(RSITE + "/titles/nana", MSITE + "/manga/nana");
    std::printf("ReliableAlternate(Nana R, Nana M) = %d (should be 1)\n", ra ? 1 : 0);
    assert(ra);
  }

  std::cout << "PASS adversarial grouping defects\n";
  return 0;
}
