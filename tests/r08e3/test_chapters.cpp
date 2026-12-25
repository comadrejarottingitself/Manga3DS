// R08E3 chapter numbering and part policy. Real include/manga_chapters.h.
#include "manga_chapters.h"
#include <cassert>
#include <cstdio>
#include <string>
using namespace m3;
using namespace m3::chap;
const char *PSITE = "https://mangapill.com";
const char *KSITE = "https://mangakatana.com";

static Key parseCh(const std::string &n, const std::string &tail = "") {
  return Parse(std::string(PSITE) + "/chapters/1-1/series-chapter-" + n +
               (tail.empty() ? "" : "-" + tail));
}

int main() {
  // Legitimate decimal comma: same number, intended behavior (not a defect).
  assert(NormalizeNumber("2,5") == "2.5");
  assert(Compare(parseCh("2.5"), parseCh("2,5")) == Match::Same);

  // Hyphen is a range, never a decimal point: it must not collapse to 2.3.
  Key range = parseCh("2-3");
  assert(NormalizeNumber("2-3").empty());
  assert(range.kind == Kind::Unknown);
  assert(Compare(range, parseCh("2.3")) != Match::Same);

  // "2.10" is not safely the same chapter as "2.1".
  assert(NormalizeNumber("2.10") == "2.1"); // numeric normalization kept
  assert(Compare(parseCh("2.10"), parseCh("2.1")) == Match::Ambiguous);
  // Same number, same spelling: Same.
  assert(Compare(parseCh("2.1"), parseCh("2.1")) == Match::Same);

  // Accented uppercase tag is recognised (Latin folding).
  assert(DetectTag("PRÓLOGO") == "prologue");
  assert(DetectTag("Prólogo") == "prologue");
  assert(Compare(parseCh("0", "prologo"), parseCh("0", "prologue")) == Match::Same);

  // Two-digit split markers are detected; whole vs split stays ambiguous.
  int part = 0, parts = 0;
  assert(DetectPart("Chapter 5 (10/12)", part, parts));
  assert(part == 10 && parts == 12);
  const Key whole = parseCh("5");
  const Key p10 = Parse(std::string(PSITE) + "/chapters/1-5/series-chapter-5", "Chapter 5 (10/12)");
  const Key p1 = Parse(std::string(PSITE) + "/chapters/1-5/series-chapter-5", "Chapter 5 (1/12)");
  assert(Compare(whole, p10) == Match::Ambiguous);
  assert(Compare(p10, p1) == Match::Different);
  // CompareParts(part 2 of 2, whole) is Ambiguous, not Different (Kilo P1-05
  // is a false positive against this source).
  Key a; a.part = 2; a.parts = 2; a.kind = Kind::Number; a.number = "5";
  Key b; b.part = 0; b.parts = 0; b.kind = Kind::Number; b.number = "5";
  assert(CompareParts(a, b) == 1);

  // FindEquivalent stays conservative: one Same plus an Ambiguous neighbour is
  // reported as ambiguous (-2) instead of an automatic restore.
  std::vector<Key> known;
  known.push_back(parseCh("2"));
  known.push_back(parseCh("2.5")); // Different from 2, used to fill the list
  Key unknownTarget = Parse(std::string(KSITE) + "/manga/x/chapter-extra", "");
  assert(unknownTarget.kind == Kind::Special); // no number, no tag: ambiguous
  assert(FindEquivalent(known, parseCh("2")) == 0);
  known.push_back(unknownTarget);
  assert(FindEquivalent(known, parseCh("2")) == -2);

  // Volumes: two known different volumes are never the same chapter.
  Key v1 = Parse(std::string(PSITE) + "/chapters/1-1/berserk-vol-1-chapter-5");
  Key v2 = Parse(std::string(PSITE) + "/chapters/1-1/berserk-vol-2-chapter-5");
  (void)v1; (void)v2;
  Key k1; k1.kind = Kind::Number; k1.number = "5"; k1.volume = "1";
  Key k2; k2.kind = Kind::Number; k2.number = "5"; k2.volume = "2";
  assert(Compare(k1, k2) == Match::Different);

  std::printf("PASS R08E3 chapter equivalence policy\n");
  return 0;
}
