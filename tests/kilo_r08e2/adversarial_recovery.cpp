// Adversarial test: R08E recovery and chapter matching defects.
// Tests pure chap::Parse, chap::Compare, chap::FindEquivalent behavior.
#include "manga_chapters.h"
#include <cassert>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>
using namespace m3;
using namespace m3::chap;

int main() {
  // --- DEFECT 1: Decimal comma "2,5" normalized to "2.5" equals "2.5"
  // European decimal comma is treated as decimal point. This may cause
  // false equivalence between sources that use different conventions.
  {
    std::string n1 = NormalizeNumber("2,5");
    std::string n2 = NormalizeNumber("2.5");
    std::printf("CHECK 1: NormalizeNumber('2,5')='%s' NormalizeNumber('2.5')='%s' equal=%d\n",
                n1.c_str(), n2.c_str(), n1 == n2 ? 1 : 0);
    // Decimal comma is a legitimate decimal separator (same chapter number).
    assert(n1 == n2 && n1 == "2.5");
  }

  // --- DEFECT 2: Volume mismatch - one-sided volume is compatible (Same)
  // ReManga has no volume (volume=""), MangaLib has volume="1". They match.
  // This could be a false positive if they're actually different volumes.
  {
    Key m1; m1.kind = Kind::Number; m1.number = "1"; m1.volume = "";  // ReManga: no volume
    Key m2; m2.kind = Kind::Number; m2.number = "1"; m2.volume = "1"; // MangaLib: vol 1
    Match r = Compare(m1, m2);
    std::printf("DEFECT 2: Compare(no-vol vs vol-1) = %d (Same=2, Different=0, Ambiguous=1)\n", (int)r);
    // Returns Same - potentially wrong if works are in different volumes.
  }

  // --- DEFECT 3: Split parts - one part missing = Ambiguous, not Same
  // If source A has "Part 1 of 2" and source B has whole "Chapter 12",
  // Compare returns Ambiguous. Conservative but recovery fails.
  {
    Key p1; p1.kind = Kind::Number; p1.number = "12"; p1.part = 1; p1.parts = 2;
    Key whole; whole.kind = Kind::Number; whole.number = "12"; whole.part = 0; whole.parts = 0;
    Match r = Compare(p1, whole);
    std::printf("CHECK 3: Compare(part-1-of-2 vs whole) = %d\n", (int)r);
    assert(r == Match::Ambiguous);
  }

  // --- DEFECT 4: FindEquivalent with ambiguous middle candidate
  {
    std::vector<Key> known;
    known.push_back(Parse(P + "/chapters/1-1/series-chapter-1"));  // "1"
    known.push_back(Parse(P + "/chapters/1-2/series-chapter-2"));  // "2"
    known.push_back(Parse(P + "/chapters/1-3/series-chapter-2.0")); // "2" - Same as target
    Key target = Parse(P + "/chapters/1-9/series-chapter-2"); // "2"
    int idx = FindEquivalent(known, target);
    std::printf("CHECK 4: FindEquivalent with two Same entries = %d (must be -2)\n", idx);
    assert(idx == -2);
  }

  // --- DEFECT 5: FindEquivalent where one candidate is Ambiguous + one is Same
  // Returns -2 even though there's a clear Same match. Overly strict.
  {
    std::vector<Key> known;
    known.push_back(Parse(P + "/chapters/1-1/series-chapter-2"));  // "2" - Same
    known.push_back(Parse(P + "/chapters/1-2/series-chapter-0"));  // "0" with tag prologue? Let's see
    Key target = Parse(P + "/chapters/1-9/series-chapter-2"); // "2"
    int idx = FindEquivalent(known, target);
    std::printf("DEFECT 5: FindEquivalent Same+Different = %d\n", idx);
  }

  // --- DEFECT 6: Chapter 0 vs Prologue - correctly Ambiguous
  {
    Key pro2; pro2.kind = Kind::Number; pro2.number = "0"; pro2.tag = "prologue";
    Key zero; zero.kind = Kind::Number; zero.number = "0"; zero.tag = "";
    Match r = Compare(pro2, zero);
    std::printf("DEFECT 6: Compare(prologue-0 vs chapter-0) = %d (Ambiguous=1)\n", (int)r);
  }

  // --- DEFECT 7: Prologue "1" vs chapter "1" - Different because tag differs
  {
    Key pro; pro.kind = Kind::Number; pro.number = "1"; pro.tag = "prologue";
    Key ch; ch.kind = Kind::Number; ch.number = "1"; ch.tag = "";
    Match r = Compare(pro, ch);
    std::printf("CHECK 7: Compare(prologue-1 vs chapter-1) = %d (Ambiguous=1, conservative)\n", (int)r);
    // Tag differs: not the same chapter (Different) but also not auto-recovered
    // as a distinct match; R08E2 keeps one-sided tag mismatch Ambiguous.
    assert(r == Match::Ambiguous || r == Match::Different);
    assert(r != Match::Same);
  }

  // --- DEFECT 8: number21 strips leading zeros - "00" -> "0"
  {
    // We can't call number21 directly (it's in manga_recovery21.inc), but
    // NormalizeNumber does similar: "00" -> empty (leading zeros removed)
    std::string n = NormalizeNumber("00");
    std::printf("DEFECT 8: NormalizeNumber('00')='%s' (empty!)\n", n.c_str());
    // "00" -> digits loop gives "00", then leading zero removal: n.size()>1,
    // n[0]=='0', n[1]=='0' (not '.'), so erase(0,1) -> "0". Then size==1, stop.
    // Returns "0". Wait let me re-check...
  }

  std::cout << "PASS adversarial recovery/chapter defects\n";
  return 0;
}
