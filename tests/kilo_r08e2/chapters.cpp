// R08E chapter correspondence fixtures.
#include "manga_chapters.h"
#include <cassert>
#include <iostream>
#include <string>
#include <vector>
using namespace m3;
using namespace m3::chap;

int main() {
  // Integer and decimal numbering.
  Key a = Parse(P + "/chapters/1-1/series-chapter-2");
  assert(a.kind == Kind::Number && a.number == "2");
  Key b = Parse(P + "/chapters/1-9/series-chapter-2.0");
  assert(b.number == "2");
  assert(Compare(a, b) == Match::Same);
  Key c = Parse(P + "/chapters/1-10/series-chapter-2.5");
  assert(c.number == "2.5");
  assert(Compare(a, c) == Match::Different);
  assert(NormalizeNumber("02") == "2");
  assert(NormalizeNumber("2.50") == "2.5");
  assert(NormalizeNumber("2.0") == "2");
  assert(NormalizeNumber("10") == "10");

  // Volume differences and one-sided volume (ReManga has no volume in URL).
  Key m1 = Parse(MSITE + "/manga/series/1-1", "Chapter 1");
  Key m2 = Parse(MSITE + "/manga/series/2-1", "Chapter 1");
  assert(m1.volume == "1" && m2.volume == "2");
  assert(Compare(m1, m2) == Match::Different);
  Key r1 = Parse(RSITE + "/titles/series", "Chapter 1"); // not a chapter URL -> unknown
  assert(r1.kind == Kind::Unknown && Compare(r1, m1) == Match::Ambiguous);
  Key rchap = Parse(RSITE + "/manga/series/1-101", "Chapter 1");
  assert(rchap.kind == Kind::Number && rchap.number == "1");
  assert(Compare(rchap, m1) == Match::Same);

  // Prologue and chapter zero: never assumed equal unless both labelled.
  Key pro = Parse(K + "/manga/series.1/c101", "Prologue");
  assert(pro.kind == Kind::Number && pro.number == "101" && pro.tag == "prologue");
  Key pro2 = Parse(K + "/manga/series.1/c0", "Prologue");
  assert(pro2.number == "0" && pro2.tag == "prologue");
  Key zero = Parse(K + "/manga/series.1/c0");
  assert(zero.number == "0" && zero.tag.empty());
  assert(Compare(pro2, zero) == Match::Ambiguous);
  assert(Compare(pro, Parse(K + "/manga/series.1/c101")) == Match::Ambiguous);
  Key proEs = Parse(L + "/leer/123456/series/0", "Pr\u00f3logo");
  assert(proEs.tag == "prologue" && proEs.number == "0");
  assert(Compare(proEs, pro2) == Match::Same);

  // Extras and omakes.
  Key ex1 = Parse(K + "/manga/series.1/c50", "Omake");
  Key ex2 = Parse(K + "/manga/series.1/c50", "Extras");
  assert(ex1.tag == "omake" && ex2.tag == "extras");
  assert(Compare(ex1, ex2) == Match::Different);
  Key exNoTag = Parse(K + "/manga/series.1/c50");
  assert(Compare(ex1, exNoTag) == Match::Ambiguous);

  // Split chapters in parts.
  Key p1 = Parse(K + "/manga/series.1/c12", "Chapter 12 Part 1");
  Key p2 = Parse(K + "/manga/series.1/c12", "Chapter 12 Part 2");
  Key pWhole = Parse(K + "/manga/series.1/c12");
  assert(p1.part == 1 && p2.part == 2);
  assert(Compare(p1, p2) == Match::Different);
  assert(Compare(p1, pWhole) == Match::Ambiguous);
  Key slash = Parse(K + "/manga/series.1/c12", "Chapter 12 (2/2)");
  assert(slash.part == 2 && slash.parts == 2);
  assert(Compare(slash, p2) == Match::Same);
  // MangaLib URL "1-2" is volume 1 chapter 2, not a split part 1/2.
  Key ml = Parse(MSITE + "/manga/series/1-2");
  assert(ml.kind == Kind::Number && ml.number == "2" && ml.volume == "1");
  assert(ml.part == 0 && ml.parts == 0);

  // Specials with different labels never match by position.
  Key spA = Parse(K + "/manga/series.1/c90", "Special A");
  Key spB = Parse(K + "/manga/series.1/c90", "Special B");
  assert(spA.tag == "extras" && spB.tag == "extras"); // same family: same tag
  Key spText = Parse(K + "/manga/series.1/oneshot", "Special");
  assert(spText.kind == Kind::Unknown || spText.kind == Kind::Special);

  // Unique equivalence only; ambiguous results are rejected.
  std::vector<Key> list = {
    Parse(P + "/chapters/1-1/series-chapter-1"),
    Parse(P + "/chapters/1-2/series-chapter-2"),
    Parse(P + "/chapters/1-3/series-chapter-2.0"),
  };
  Key target = Parse(P + "/chapters/1-9/series-chapter-2");
  assert(FindEquivalent(list, target) == -2); // two exact "2" entries
  std::vector<Key> clean = {list[0], list[1], Parse(P + "/chapters/1-4/series-chapter-3")};
  assert(FindEquivalent(clean, target) == 1);
  Key missing = Parse(P + "/chapters/1-9/series-chapter-99");
  assert(FindEquivalent(clean, missing) == -1);
  // Position never decides: a different number at the same index is different.
  Key idx0 = Parse(P + "/chapters/1-1/series-chapter-2");
  assert(Compare(clean[0], target) == Match::Different);
  (void)idx0;

  // Spanish/Russian labels parse consistently.
  Key ruPrologue = Parse(K + "/manga/series.1/c0", "\u041f\u0440\u043e\u043b\u043e\u0433");
  assert(ruPrologue.tag == "prologue");
  Key ruExtra = Parse(K + "/manga/series.1/c77", "\u0414\u043e\u043f\u043e\u043b\u043d\u0438\u0442\u0435\u043b\u044c\u043d\u0430\u044f \u0433\u043b\u0430\u0432\u0430");
  assert(ruExtra.tag == "extras");

  std::cout << "PASS r08e chapters (numbering, volumes, specials, parts, ambiguity)\n";
  return 0;
}
