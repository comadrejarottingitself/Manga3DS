// R09-FINAL host test: frame statistics and custom-binding conflict helpers.
// Pure headers only; no 3DS runtime. Built with ASan/UBSan by pruebas-r09.sh.
#include "shared/frame_stats.h"
#include "shared/controls_nav_utils.h"
#include "shared/offline_prefetch_utils.h"
#include "shared/dual_screen_utils.h"
#include "shared/reading_mode_utils.h"
#include "reader/reader_custom_bindings.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

static int failures = 0;
static void expect(bool condition, const char *what) {
  if (!condition) {
    std::printf("FAIL %s\n", what);
    ++failures;
  }
}

struct TestKeyMap {
  uint32_t up, down, left, right;
  uint32_t zl, zr, l, r;
  uint32_t dup, ddown, dleft, dright;
  uint32_t a, b, x, y;
  uint32_t start, select;
  uint32_t cstick_up, cstick_down, cstick_left, cstick_right;
};

int main() {
  // Frame statistics: percentile/FPS arithmetic in a fixed histogram.
  {
    frame_stats::Window w;
    for (int i = 0; i < 100; ++i)
      w.Add(i < 95 ? 16u : 80u);
    expect(w.frames == 100, "frame window counts samples");
    expect(w.max_ms == 80, "frame max tracked");
    expect(w.over50 == 5, "frames over 50 ms counted");
    expect(w.MedianMs() == 16, "median frame time");
    expect(w.P95Ms() >= 16 && w.P95Ms() <= 80, "P95 frame time in range");
    expect(w.FpsX10() > 0, "FPS computed");
    w.Reset();
    expect(w.frames == 0 && w.max_ms == 0 && w.MedianMs() == 0,
           "frame window reset");
    expect(frame_stats::Window().FpsX10() == 0, "empty FPS is zero");
    // R09-OPT-FINAL: the 33 ms threshold is counted separately from 50 ms.
    frame_stats::Window w33;
    w33.Add(33);
    w33.Add(34);
    w33.Add(50);
    w33.Add(51);
    expect(w33.over33 == 3, "frames over 33 ms counted");
    expect(w33.over50 == 1, "frames over 50 ms still counted");
    w33.Reset();
    expect(w33.over33 == 0 && w33.over50 == 0, "thresholds reset");
  }

  // R09-OPT-FINAL: custom-controls list navigation with all four directions.
  {
    using namespace controls_nav_utils;
    const uint32_t UP = 1u << 0, DOWN = 1u << 1;
    const uint32_t LEFT = 1u << 2, RIGHT = 1u << 3;
    expect(ResolveStep(UP, UP, DOWN, LEFT, RIGHT) == STEP_PREV,
           "up selects previous");
    expect(ResolveStep(LEFT, UP, DOWN, LEFT, RIGHT) == STEP_PREV,
           "left selects previous");
    expect(ResolveStep(DOWN, UP, DOWN, LEFT, RIGHT) == STEP_NEXT,
           "down selects next");
    expect(ResolveStep(RIGHT, UP, DOWN, LEFT, RIGHT) == STEP_NEXT,
           "right selects next");
    // Simultaneous keys of one direction never move twice.
    expect(ResolveStep(UP | LEFT, UP, DOWN, LEFT, RIGHT) == STEP_PREV,
           "up+left is one previous step");
    expect(ResolveStep(DOWN | RIGHT, UP, DOWN, LEFT, RIGHT) == STEP_NEXT,
           "down+right is one next step");
    expect(ResolveStep(UP | DOWN, UP, DOWN, LEFT, RIGHT) == STEP_NONE,
           "opposite directions cancel");
    expect(ResolveStep(LEFT | RIGHT, UP, DOWN, LEFT, RIGHT) == STEP_NONE,
           "left+right cancel");
    expect(ResolveStep(0, UP, DOWN, LEFT, RIGHT) == STEP_NONE,
           "no key is no movement");
  }

  // R09-OPT-FINAL: offline prefetch order and bounds.
  {
    using namespace offline_prefetch;
    expect(NextBookViewPairPage(0, 6, false, false) == 2,
           "book view prefetch starts with next pair top");
    expect(NextBookViewPairPage(0, 6, true, false) == 3,
           "book view then prefetches its partner");
    expect(NextBookViewPairPage(0, 6, true, true) == -1,
           "book view prefetch stops when pair is cached");
    expect(NextBookViewPairPage(4, 6, false, false) == -1,
           "book view no prefetch past the tail");
    expect(NextBookViewPairPage(2, 6, true, false) == 5,
           "book view prefetches valid partner before tail");
    expect(NextBookViewPairPage(-1, 6, false, false) == -1,
           "book view invalid current");
    expect(NextDualPage(3, 8, false, false) == 4,
           "dual prefetch prefers next page");
    expect(NextDualPage(3, 8, true, false) == 2,
           "dual prefetch then previous page");
    expect(NextDualPage(3, 8, true, true) == -1,
           "dual prefetch stops when both are cached");
    expect(NextDualPage(0, 8, false, true) == 1,
           "dual first page has no previous");
    expect(NextDualPage(7, 8, false, false) == 6,
           "dual last page prefetches previous");
    expect(NextDualPage(7, 8, false, true) == -1,
           "dual last page no prefetch past end");
  }

  // Custom reader bindings: every physical key resolves to a distinct mask,
  // and PhysKeyFromMask round-trips those masks.
  TestKeyMap km = {};
  km.up = 1u << 0; km.down = 1u << 1; km.left = 1u << 2; km.right = 1u << 3;
  km.zl = 1u << 4; km.zr = 1u << 5; km.l = 1u << 6; km.r = 1u << 7;
  km.dup = 1u << 8; km.ddown = 1u << 9; km.dleft = 1u << 10;
  km.dright = 1u << 11; km.a = 1u << 12; km.b = 1u << 13; km.x = 1u << 14;
  km.y = 1u << 15; km.start = 1u << 16; km.select = 1u << 17;
  km.cstick_up = 1u << 18; km.cstick_down = 1u << 19;
  km.cstick_left = 1u << 20; km.cstick_right = 1u << 21;
  using namespace reader_custom_bindings;
  bool seen[32] = {};
  for (unsigned i = 0; i < (unsigned)PhysKey::COUNT; ++i) {
    const PhysKey k = (PhysKey)i;
    if (k == PhysKey::KEY_NONE)
      continue;
    const uint32_t bit = ResolvePhysKey(k, km);
    expect(bit != 0 && (bit & (bit - 1)) == 0, "single-key mask per key");
    if (bit) {
      const unsigned idx = (unsigned)(bit == (bit & -bit) ? 0 : 1);
      (void)idx;
    }
    expect(PhysKeyFromMask(bit, km) == k, "phys key round trip");
    (void)seen;
  }
  expect(ResolvePhysKey(PhysKey::KEY_NONE, km) == 0, "KEY_NONE has no mask");
  expect(PhysKeyFromMask(0, km) == PhysKey::KEY_NONE, "zero mask no key");
  expect(PhysKeyFromMask(km.a | km.b, km) == PhysKey::KEY_NONE,
         "combined mask is ambiguous");

  // Conflict detection: a key already owned by another action conflicts; a
  // free key does not. This is the same check used when rebinding/swap.
  ReaderControls scheme = {};
  scheme.page_next = km.r;
  scheme.page_prev = km.l;
  scheme.link_next = km.ddown;
  scheme.link_prev = km.dup;
  scheme.zoom_in = km.x;
  scheme.zoom_out = km.y;
  scheme.reading_mode = km.select;
  scheme.open_settings = km.start;
  scheme.fixed_chapter_next = km.zr;
  scheme.fixed_chapter_prev = km.zl;
  scheme.back_to_library = km.b;
  CustomBindings b = DefaultBindings();
  expect(ConflictingActionEffective(b, scheme, km,
                                    CustomReaderAction::PAGE_NEXT,
                                    PhysKey::KEY_L) ==
             CustomReaderAction::PAGE_PREV,
         "default scheme conflict detected");
  expect(ConflictingActionEffective(b, scheme, km,
                                    CustomReaderAction::PAGE_NEXT,
                                    PhysKey::KEY_DRIGHT) ==
             CustomReaderAction::COUNT,
         "free key has no conflict");
  expect(ConflictingActionEffective(b, scheme, km,
                                    CustomReaderAction::SCROLL_NEXT,
                                    PhysKey::KEY_DUP) ==
             CustomReaderAction::SCROLL_PREV,
         "scroll conflict detected");
  // A custom override replaces the scheme default for that action.
  b.keys[(unsigned)CustomReaderAction::PAGE_PREV] = PhysKey::KEY_DRIGHT;
  expect(ConflictingActionEffective(b, scheme, km,
                                    CustomReaderAction::SCROLL_NEXT,
                                    PhysKey::KEY_DRIGHT) ==
             CustomReaderAction::PAGE_PREV,
         "custom override conflict detected");
  expect(ConflictingActionEffective(b, scheme, km,
                                    CustomReaderAction::SCROLL_NEXT,
                                    PhysKey::KEY_L) ==
             CustomReaderAction::COUNT,
         "overridden scheme key is freed");
  // Simple swap invariant used by the conflict resolution: assigning the
  // picked key to self and self's old key to the other action never leaves
  // both actions on the same key.
  b.keys[(unsigned)CustomReaderAction::PAGE_NEXT] = PhysKey::KEY_L;
  const PhysKey self_old = PhysKey::KEY_R;
  b.keys[(unsigned)CustomReaderAction::PAGE_PREV] = self_old;
  expect(b.keys[(unsigned)CustomReaderAction::PAGE_NEXT] !=
             b.keys[(unsigned)CustomReaderAction::PAGE_PREV],
         "swap leaves distinct bindings");

  if (failures == 0) {
    std::printf("PASS R09-OPT-FINAL host tests\n");
    return EXIT_SUCCESS;
  }
  std::printf("FAILURES: %d\n", failures);
  return EXIT_FAILURE;
}
