// R09-BOOKVIEW host test: pair geometry, reading order and pair navigation.
// Pure header, no 3DS dependencies. Run with ASan/UBSan via pruebas-r09.sh.
#include "shared/book_view_utils.h"
#include "shared/dual_screen_utils.h"
#include "shared/controls_menu_layout.h"
#include "shared/reading_mode_utils.h"
#include "shared/text_screen_geometry.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>

using namespace book_view_utils;

static int failures = 0;

static void expect(bool condition, const char *what) {
  if (!condition) {
    std::printf("FAIL %s\n", what);
    ++failures;
  }
}

static void expect_pair(int current, int count, int first, int second,
                        bool has_second, const char *what) {
  const Pair p = ResolvePair(current, count);
  if (p.first != first || p.second != second || p.has_second != has_second) {
    std::printf("FAIL %s: got (%d,%d,%d)\n", what, p.first, p.second,
                (int)p.has_second);
    ++failures;
    return;
  }
  std::printf("PASS %s\n", what);
}

int main() {
  // Single-page chapter: no partner, no bogus overflow.
  expect_pair(0, 1, 0, -1, false, "1 page resolves alone");
  expect_pair(0, 0, 0, -1, false, "empty chapter is safe");
  expect_pair(5, 1, 0, -1, false, "out of range clamps");

  // Two pages: one complete pair.
  expect_pair(0, 2, 0, 1, true, "2 pages pair 0+1");
  expect_pair(1, 2, 1, -1, false, "2 pages last page alone");

  // Odd chapter: final page is displayed alone.
  expect_pair(0, 3, 0, 1, true, "3 pages pair 0+1");
  expect_pair(2, 3, 2, -1, false, "3 pages trailing page alone");

  // Even chapter.
  expect_pair(0, 4, 0, 1, true, "4 pages pair 0+1");
  expect_pair(2, 4, 2, 3, true, "4 pages pair 2+3");

  // Multiple-page chapter stays inside the range.
  expect_pair(98, 100, 98, 99, true, "100 pages pair 98+99");
  expect_pair(99, 100, 99, -1, false, "100 pages last alone");

  // Reading order: first page is always the lower index (right page).
  for (int count = 1; count <= 7; ++count) {
    for (int page = 0; page < count; ++page) {
      const Pair p = ResolvePair(page, count);
      expect(p.first == page, "first is current");
      if (p.has_second)
        expect(p.second == p.first + 1, "second follows first");
      else
        expect(p.second == -1, "no second when absent");
    }
  }

  // Pair advance and back: by two, clamped, no unsigned underflow.
  expect(AdvancePair(0, 10, 1) == 2, "forward 0 -> 2");
  expect(AdvancePair(2, 10, 1) == 4, "forward 2 -> 4");
  expect(AdvancePair(2, 10, -1) == 0, "back 2 -> 0");
  expect(AdvancePair(1, 10, -1) == 0, "back 1 clamps to 0");
  expect(AdvancePair(0, 10, -1) == 0, "back at start is a no-op");
  expect(AdvancePair(9, 10, 1) == 9, "forward at end is a no-op");
  expect(AdvancePair(7, 9, 1) == 8, "forward on odd tail lands on last");
  expect(AdvancePair(8, 9, -1) == 6, "back from solo tail -> 6");
  expect(AdvancePair(0, 1, 1) == 0, "single page cannot advance");
  expect(AdvancePair(0, 0, 1) == 0, "empty chapter cannot advance");

  expect(HasPairPartner(0, 2), "partner exists on first of two");
  expect(!HasPairPartner(1, 2), "no partner on last of two");
  expect(!HasPairPartner(0, 1), "no partner in single page");
  expect(!HasPairPartner(-1, 3), "negative index has no partner");

  // Walk the whole chapter forward; every turn moves forward, never past the
  // last page, and the walk terminates (including a solo trailing page).
  for (int count = 1; count <= 20; ++count) {
    int page = 0;
    int steps = 0;
    for (;;) {
      const int next = AdvancePair(page, count, 1);
      expect(next >= page && next <= count - 1, "walk stays in range");
      if (next == page)
        break;
      page = next;
      if (++steps > count) {
        expect(false, "walk terminates");
        break;
      }
    }
    expect(page == count - 1 || page == count - 2,
           "walk ends on the tail pair");
  }

  // Rotation geometry: Book View uses the portrait buffers, one page on each
  // screen, fitted without changing the physical aspect.
  using namespace text_screen_geometry;
  const ScreenGeometry top =
      ResolveTextScreenGeometry(orientation_utils::ORIENT_TURNED_LEFT, true);
  const ScreenGeometry bottom =
      ResolveTextScreenGeometry(orientation_utils::ORIENT_TURNED_LEFT, false);
  expect(top.width == 240 && top.height == 400, "top portrait 240x400");
  expect(bottom.width == 240 && bottom.height == 320,
         "bottom portrait 240x320");
  const ScreenGeometry wide =
      ResolveTextScreenGeometry(orientation_utils::ORIENT_LANDSCAPE, true);
  expect(wide.width == 400 && wide.height == 240,
         "landscape geometry unchanged");

  // R09-FINAL: the reading-mode selector always cycles the same four states,
  // even when no book is open. Support for the current format must not gate
  // the cycle.
  using namespace reading_mode_utils;
  expect((int)MODE_VERTICAL == 0 && (int)MODE_HORIZONTAL == 1 &&
             (int)MODE_BOOK_VIEW == 2 && (int)MODE_DUAL_SCREEN == 3,
         "picker indices match the four mode values");
  expect(Current(false, false, false) == MODE_VERTICAL,
         "portrait, no flags = normal");
  expect(Current(false, true, false) == MODE_BOOK_VIEW,
         "portrait + book flag = book view");
  expect(Current(true, false, false) == MODE_HORIZONTAL,
         "landscape, no dual = horizontal");
  expect(Current(true, false, true) == MODE_DUAL_SCREEN,
         "landscape + dual flag = dual screen");
  expect(Current(false, true, true) == MODE_BOOK_VIEW,
         "portrait keeps book view even with stale dual flag");
  expect(Next(MODE_VERTICAL) == MODE_HORIZONTAL, "normal -> landscape");
  expect(Next(MODE_HORIZONTAL) == MODE_BOOK_VIEW,
         "landscape -> book view");
  expect(Next(MODE_BOOK_VIEW) == MODE_DUAL_SCREEN,
         "book view -> dual screen");
  expect(Next(MODE_DUAL_SCREEN) == MODE_VERTICAL,
         "dual screen -> normal");
  Mode mode = MODE_VERTICAL;
  for (int i = 0; i < 12; ++i) {
    mode = Next(mode);
    expect(mode == MODE_VERTICAL || mode == MODE_HORIZONTAL ||
               mode == MODE_BOOK_VIEW || mode == MODE_DUAL_SCREEN,
           "cycle stays inside the four states");
  }
  expect(UsesBookView(MODE_BOOK_VIEW) && !UsesBookView(MODE_VERTICAL) &&
             !UsesBookView(MODE_HORIZONTAL) && !UsesBookView(MODE_DUAL_SCREEN),
         "only book view sets the book-view flag");
  expect(UsesDualScreen(MODE_DUAL_SCREEN) &&
             !UsesDualScreen(MODE_BOOK_VIEW) &&
             !UsesDualScreen(MODE_HORIZONTAL),
         "only dual screen sets the dual-screen flag");
  expect(UsesLandscape(MODE_HORIZONTAL) && UsesLandscape(MODE_DUAL_SCREEN) &&
             !UsesLandscape(MODE_VERTICAL) && !UsesLandscape(MODE_BOOK_VIEW),
         "landscape and dual screen use landscape geometry");

  // R09-FINAL: Dual Screen geometry. One page spans both screens with a
  // common scale, correct aspect ratio and a hinge overlap band.
  using namespace dual_screen_utils;
  const Geometry dg = ComputeGeometry(400, 240, 320, 240);
  expect(dg.usable_w == 320 && dg.top_x == 40 && dg.bottom_x == 0,
         "dual canvas centered on the wide top screen");
  expect(dg.overlap == 16 && dg.virtual_w == 320 && dg.virtual_h == 464,
         "dual virtual canvas is 320x464 with 16 px overlap");
  {
    Slice sl[2];
    expect(ComputeSlices(dg, 800, 1200, 1.0f, 0.5f, 0.5f, sl),
           "dual zoom 1 produces slices");
    expect(sl[0].visible && sl[1].visible, "both screens visible at zoom 1");
    expect(sl[0].page_left == 0.0f && sl[0].page_width > 0.999f &&
               sl[1].page_left == 0.0f && sl[1].page_width > 0.999f,
           "zoom 1 shows the whole page width without cropping");
    expect(sl[0].y == 0 && sl[0].x >= 40 && sl[0].x + sl[0].w <= 360,
           "top slice stays inside the top screen centered");
    expect(sl[1].y == 0 && sl[1].x >= 0 && sl[1].x + sl[1].w <= 320,
           "bottom slice stays inside the bottom screen");
    expect(sl[0].page_top <= 0.001f && sl[1].page_top > 0.0f &&
               sl[1].page_top + sl[1].page_height >= 0.999f,
           "top starts the page and bottom reaches its end");
    const float top_bottom = sl[0].page_top + sl[0].page_height;
    const float overlap = top_bottom - sl[1].page_top;
    expect(overlap > 0.0f && overlap < 0.05f,
           "slices share a small hinge overlap instead of a gap");
    // Uniform aspect: destination ratio matches the source crop ratio.
    const float top_src_ratio =
        (sl[0].page_width * 800.0f) / (sl[0].page_height * 1200.0f);
    const float top_dst_ratio = (float)sl[0].w / (float)sl[0].h;
    const float bottom_src_ratio =
        (sl[1].page_width * 800.0f) / (sl[1].page_height * 1200.0f);
    const float bottom_dst_ratio = (float)sl[1].w / (float)sl[1].h;
    expect(std::fabs(top_src_ratio - top_dst_ratio) < 0.03f,
           "top slice aspect matches source (no stretch)");
    expect(std::fabs(bottom_src_ratio - bottom_dst_ratio) < 0.03f,
           "bottom slice aspect matches source (no stretch)");
  }
  {
    Slice sl[2];
    expect(ComputeSlices(dg, 800, 1200, 2.25f, 0.5f, 0.5f, sl),
           "dual zoom produces slices");
    expect(sl[0].page_width < 0.75f && sl[1].page_width < 0.75f,
           "zoom crops to the visible page region");
    expect(sl[0].visible && sl[1].visible, "zoom keeps both screens active");
    const float top_bottom = sl[0].page_top + sl[0].page_height;
    expect(std::fabs(top_bottom - sl[1].page_top - 16.0f / 464.0f) < 0.02f,
           "zoom preserves hinge continuity");
    // Panning clamps the crop inside the page.
    Slice edge[2];
    expect(ComputeSlices(dg, 800, 1200, 2.25f, 0.0f, 1.0f, edge),
           "edge pan produces slices");
    expect(edge[0].page_left >= -0.001f && edge[1].page_left >= -0.001f,
           "left pan clamps to the page");
    expect(edge[0].page_top >= -0.001f && edge[1].page_top >= -0.001f,
           "top pan clamps to the page");
    expect(edge[0].page_left + edge[0].page_width <= 1.001f &&
               edge[0].page_top + edge[0].page_height <= 1.001f,
           "edge pan never leaves the page");
  }
  {
    // Invalid inputs are rejected cleanly.
    Slice sl[2];
    expect(!ComputeSlices(dg, 0, 1200, 1.0f, 0.5f, 0.5f, sl),
           "zero page width rejected");
    expect(!ComputeSlices(dg, 800, 1200, 0.0f, 0.5f, 0.5f, sl),
           "zero zoom rejected");
  }
  // R09D: the custom-controls menu keeps two columns. No action name may
  // reach the button column, and no value may leave the screen.
  using namespace controls_menu_layout;
  struct AdvanceCase {
    const char *value;
    int advance;
  };
  const AdvanceCase cases[] = {
      {"[START]", 52}, {"[(по умолчанию)]", 118}, {"[C-Stick derecha]", 112}};
  for (const AdvanceCase &c : cases) {
    const Columns cols =
        ComputeColumns(320, 4, 4, 16, c.advance, 44, 16);
    expect(cols.label_max_w > 100, "label column keeps usable width");
    expect(cols.label_x + cols.label_max_w <= cols.value_x,
           "label column stops before the button column");
    expect(cols.value_x >= cols.label_x + cols.label_max_w,
           "columns never overlap");
    expect(cols.value_x + cols.value_w <= 320 - 4,
           "button column stays inside the screen");
    expect(cols.value_w >= c.advance || cols.value_w == (320 - 8 - 16) / 2,
           "button column keeps its measured width when it fits");
  }
  {
    // A pathological value must not eat the whole screen.
    const Columns cols = ComputeColumns(320, 4, 4, 16, 900, 44, 16);
    expect(cols.value_w == (320 - 8 - 16) / 2, "oversized value column capped");
    expect(cols.label_max_w > 0, "label column survives an oversized value");
  }
  // Truncation never splits a UTF-8 character and never exceeds the limit.
  // Monospace stand-in: 7 px per ASCII byte, 8 px per Cyrillic character.
  MeasureFn measure = [](const char *text, size_t bytes, void *context) {
    (void)context;
    int w = 0;
    for (size_t i = 0; i < bytes;) {
      const size_t n = Utf8CharLen((const unsigned char *)text + i);
      w += ((const unsigned char *)text)[i] < 0x80 ? 7 : 8;
      i += n;
    }
    return w;
  };
  const char *es = "Capitulo siguiente";
  expect(FitPrefixBytes(es, 1000, measure, NULL) == std::strlen(es),
         "full text fits when the limit is wide");
  const size_t cut = FitPrefixBytes(es, 70, measure, NULL);
  expect(cut > 0 && cut < std::strlen(es), "long text is cut");
  expect(measure(es, cut, NULL) <= 70, "cut respects the pixel limit");
  const char *ru = "Настраиваемое управление";
  const size_t ru_cut = FitPrefixBytes(ru, 66, measure, NULL);
  expect(ru_cut > 0 && ru_cut < std::strlen(ru), "cyrillic text is cut");
  expect(measure(ru, ru_cut, NULL) <= 66, "cyrillic cut respects the limit");
  expect(Utf8CharLen((const unsigned char *)ru + ru_cut) >= 2,
         "cut lands on a cyrillic character boundary");
  expect(FitPrefixBytes("", 100, measure, NULL) == 0, "empty text fits");
  expect(FitPrefixBytes(es, 0, measure, NULL) == 0, "zero width fits nothing");

  if (failures == 0) {
    std::printf("PASS R09 Book View pair geometry\n");
    return EXIT_SUCCESS;
  }
  std::printf("FAILURES: %d\n", failures);
  return EXIT_FAILURE;
}
