// Adversarial test: R08E base() bug - providerOf("X") defaults to 'P'
// so base(single_char) always returns MangaPill's base.
#include "manga_parse.h"
#include <cassert>
#include <cstdio>
#include <iostream>
#include <string>
using namespace m3;

int main() {
  // base() extracts provider from the URL string, but a single char like "R"
  // doesn't match any known provider prefix, so providerOf returns 'P' (default).
  std::printf("base('R')=%s (expected %s)\n", base("R").c_str(), RSITE.c_str());
  std::printf("base('M')=%s (expected %s)\n", base("M").c_str(), MSITE.c_str());
  std::printf("base('L')=%s (expected %s)\n", base("L").c_str(), L.c_str());
  std::printf("base('I')=%s (expected %s)\n", base("I").c_str(), I.c_str());
  std::printf("base('K')=%s (expected %s)\n", base("K").c_str(), K.c_str());
  std::printf("base('P')=%s (expected %s)\n", base("P").c_str(), P.c_str());

  // R08E2: explicit baseOfProvider(char) maps every provider key correctly.
  assert(baseOfProvider('R') == RSITE);
  assert(baseOfProvider('M') == MSITE);
  assert(baseOfProvider('L') == L);
  assert(baseOfProvider('I') == I);
  assert(baseOfProvider('K') == K);
  assert(baseOfProvider('P') == P);
  // Unknown hosts are no longer misattributed to MangaPill.
  assert(providerOf("https://unknown.example/x") == 0);
  assert(baseOfProvider('R') != P && baseOfProvider('K') != P);
  std::printf("FIXED: baseOfProvider(char) maps all six providers; unknown hosts=0\n");
  return 0;
}
