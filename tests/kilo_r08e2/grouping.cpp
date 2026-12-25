// R08E grouping and normalization fixtures (ES / EN / RU).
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
                   const std::string &alt = "", const std::string &author = "",
                   const std::string &year = "", const std::string &ext = "") {
  Candidate c;
  c.provider = p;
  c.url = url;
  c.title = title;
  c.altTitle = alt;
  c.author = author;
  c.year = year;
  c.externalId = ext;
  return c;
}

int main() {
  // Unicode normalization: accents, punctuation, Cyrillic case and ё.
  assert(Normalize("Chainsaw Man") == "chainsaw man");
  assert(Normalize("  ¡Chainsaw—Man!  ") == "chainsaw man");
  assert(Normalize("Autom\u00e1tico") == "automatico");
  assert(Normalize("El\u00f1e") == "elne");
  assert(Normalize("Pok\u00e9mon") == "pokemon");
  assert(Normalize("\u0411\u0435\u0440\u0441\u0435\u0440\u043a") == "\u0431\u0435\u0440\u0441\u0435\u0440\u043a");
  assert(Normalize("\u0427\u0451\u0440\u043d\u044b\u0439 \u041f\u0440\u0438\u0437\u044b\u0432\u0430\u0442\u0435\u043b\u044c") ==
         "\u0447\u0435\u0440\u043d\u044b\u0439 \u043f\u0440\u0438\u0437\u044b\u0432\u0430\u0442\u0435\u043b\u044c");
  assert(Normalize("Ruso: \u041c\u0430\u0433\u0438\u0447\u0435\u0441\u043a\u0430\u044f \u0431\u0438\u0442\u0432\u0430") ==
         "ruso \u043c\u0430\u0433\u0438\u0447\u0435\u0441\u043a\u0430\u044f \u0431\u0438\u0442\u0432\u0430");

  // Variant classification keeps sequels/spinoffs/novels/specials apart.
  assert(DetectVariant(Normalize("Berserk")) == Variant::Main);
  assert(DetectVariant(Normalize("Berserk: Season 2")) == Variant::Sequel);
  assert(DetectVariant(Normalize("Berserk Sequel")) == Variant::Sequel);
  assert(DetectVariant(Normalize("Berserk Spin-off")) == Variant::Spinoff);
  assert(DetectVariant(Normalize("Berserk Prequel")) == Variant::Prequel);
  assert(DetectVariant(Normalize("Berserk Remake")) == Variant::Remake);
  assert(DetectVariant(Normalize("Berserk Novel")) == Variant::Novel);
  assert(DetectVariant(Normalize("Berserk Especial")) == Variant::Special);
  assert(DetectVariant(Normalize("\u0411\u0435\u0440\u0441\u0435\u0440\u043a \u041f\u0440\u0438\u043a\u0432\u0435\u043b")) == Variant::Prequel);
  assert(DetectVariant(Normalize("\u0411\u0435\u0440\u0441\u0435\u0440\u043a 2 \u0441\u0435\u0437\u043e\u043d")) == Variant::Sequel);

  // Exact matches across the two providers of each language.
  Meta a; a.title = "Chainsaw Man";
  Meta b; b.title = "Chainsaw Man (Official)";
  assert(MatchMeta(a, b).tier == Match::None); // different normalized titles
  b.title = "\u00a1Chainsaw Man!";
  assert(MatchMeta(a, b).tier == Match::Exact);
  b.title = "\u0427\u0435\u0439\u043d\u0441\u043e \u041c\u0435\u043d"; // alt title
  a.altTitle = "\u0427\u0435\u0439\u043d\u0441\u043e \u041c\u0435\u043d";
  assert(MatchMeta(a, b).tier == Match::Exact);
  a.altTitle.clear();

  // Spanish accent/punctuation equivalence.
  Meta es1; es1.title = "El ni\u00f1o y la bestia";
  Meta es2; es2.title = "El nino y la bestia.";
  assert(MatchMeta(es1, es2).tier == Match::Exact);

  // Negative: sequel, prequel, spinoff, remake, novel, special never group.
  Meta base; base.title = "Berserk";
  for (const char *v : {"Berserk II", "Berserk Season 2", "Berserk Spin-off",
                        "Berserk Prequel", "Berserk Remake", "Berserk Novel",
                        "Berserk Especial", "Berserk: Gaiden"}) {
    Meta o; o.title = v;
    assert(MatchMeta(base, o).tier == Match::None);
  }
  // Negative: similar but distinct titles stay apart.
  for (const char *v : {"Berserk of Gluttony", "Berserk Max", "Berserk 2",
                        "Chainsaw Man Buddy Stories", "Chainsaw Man 2"}) {
    Meta o; o.title = v;
    assert(MatchMeta(base, o).tier == Match::None);
  }
  // Cyrillic distinct titles.
  Meta ru1; ru1.title = "\u0411\u0435\u0440\u0441\u0435\u0440\u043a";
  Meta ru2; ru2.title = "\u0411\u0435\u0440\u0441\u0435\u0440\u043a \u043e\u0431\u0436\u043e\u0440\u0441\u0442\u0432\u0430";
  assert(MatchMeta(ru1, ru2).tier == Match::None);
  Meta ru3; ru3.title = "\u0411\u0451\u0440\u0441\u0435\u0440\u043a"; // ё folds to е
  assert(MatchMeta(ru1, ru3).tier == Match::Exact);
  Meta ru4; ru4.title = "\u0411\u0435\u0440\u0435\u0433";
  assert(MatchMeta(ru1, ru4).tier == Match::None);

  // Ambiguous: same provider duplicate stays separate, not merged.
  {
    std::vector<Candidate> c = {
      C('P', P + "/manga/1/a", "Berserk"),
      C('P', P + "/manga/2/b", "Berserk"),
      C('K', K + "/manga/berserk.1", "Berserk"),
    };
    GroupOutcome o = GroupCandidates(c, Lang::En);
    assert(o.groups.size() == 3); // P duplicate blocks K merge conservatively
    assert(o.rejectReasons["ambiguous-provider"] >= 1);
  }
  // Positive: one per provider merges into one entry.
  {
    std::vector<Candidate> c = {
      C('P', P + "/manga/1/chainsaw-man", "Chainsaw Man", "", "Tatsuki Fujimoto"),
      C('K', K + "/manga/chainsaw-man.55", "\u00a1Chainsaw Man!", "", "Tatsuki Fujimoto"),
    };
    GroupOutcome o = GroupCandidates(c, Lang::En);
    assert(o.groups.size() == 1 && o.groups[0].members.size() == 2);
    assert(o.groups[0].members[0].provider == 'P');
    assert(o.groups[0].members[1].provider == 'K');
  }
  // Language isolation: English provider never groups with Russian provider.
  {
    std::vector<Candidate> c = {
      C('R', RSITE + "/titles/berserk", "\u0411\u0435\u0440\u0441\u0435\u0440\u043a"),
      C('M', MSITE + "/manga/berserk", "\u0411\u0435\u0440\u0441\u0435\u0440\u043a"),
      C('P', P + "/manga/1/berserk", "Berserk"),
    };
    GroupOutcome ru = GroupCandidates(c, Lang::Ru);
    assert(ru.groups.size() == 1); // R+M merged, P rejected for language
    assert(ru.groups[0].members.size() == 2);
    assert(ru.rejectReasons["language"] == 1);
  }
  // Spanish pair groups with accented title difference.
  {
    std::vector<Candidate> c = {
      C('L', L + "/manga/123456/el-nino", "El ni\u00f1o"),
      C('I', I + "/ver/manga/el-nino/abcdefghijklmnopqrstuvwxyz", "El nino"),
    };
    GroupOutcome o = GroupCandidates(c, Lang::Es);
    assert(o.groups.size() == 1 && o.groups[0].members.size() == 2);
  }

  // Efficiency: blocking index keeps 3000 candidates fast and bounded.
  {
    std::vector<Candidate> many;
    for (int i = 0; i < 3000; ++i) {
      char p = (i % 2) ? 'P' : 'K';
      std::string baseUrl = p == 'P' ? P + "/manga/" + std::to_string(i) + "/title"
                                    : K + "/manga/title-" + std::to_string(i) + ".1";
      many.push_back(C(p, baseUrl, "Title " + std::to_string(i)));
    }
    GroupOutcome o = GroupCandidates(many, Lang::En);
    assert(o.groups.size() == 3000);
  }
  // ReliableAlternate only same language and same normalized slug.
  assert(ReliableAlternate(P + "/manga/1/kuro", K + "/manga/kuro.40"));
  assert(!ReliableAlternate(P + "/manga/1/kuro", K + "/manga/other.40"));
  assert(!ReliableAlternate(P + "/manga/1/kuro", RSITE + "/titles/kuro"));
  assert(ReliableAlternate(RSITE + "/titles/kuro", MSITE + "/manga/kuro"));
  std::cout << "PASS r08e grouping (ES/EN/RU positives, negatives, ambiguous)\n";
  return 0;
}
