#pragma once

// R09D-BOOKVIEW: pure geometry for the custom-controls menu.
//
// The menu has two columns: the action name on the left and the assigned
// button on the right. The button column keeps a fixed width, so no row can
// push the button text over the action name or past the screen edge.
// Pure header, host-testable without the 3DS toolchain.

#include <cstddef>
#include <cstring>

namespace controls_menu_layout {

struct Columns {
  int label_x;     // x of the action name
  int label_max_w; // widest action name that fits
  int value_x;     // x of the assigned-button column
  int value_w;     // reserved fixed width of the assigned-button column
};

// screen_w: logical width of the screen.
// row_x: left margin shared by every row.
// right_margin: free space kept at the right edge.
// marker_w: width of the "> " selection marker.
// value_advance: measured width of the widest assigned-button text.
// min_value_w: floor for the button column.
// gap: minimum space between the two columns.
inline Columns ComputeColumns(int screen_w, int row_x, int right_margin,
                              int marker_w, int value_advance, int min_value_w,
                              int gap) {
  Columns c = {row_x + marker_w, 0, screen_w - right_margin, 0};
  const int span = screen_w - right_margin - row_x;
  c.value_w = value_advance > min_value_w ? value_advance : min_value_w;
  const int half = (span - marker_w) / 2;
  if (half > 0 && c.value_w > half)
    c.value_w = half;
  if (c.value_w < 0)
    c.value_w = 0;
  c.value_x = screen_w - right_margin - c.value_w;
  c.label_max_w = c.value_x - gap - c.label_x;
  if (c.label_max_w < 0)
    c.label_max_w = 0;
  return c;
}

// Byte length of one UTF-8 sequence at p. Invalid lead bytes count as one.
inline size_t Utf8CharLen(const unsigned char *p) {
  if (!p || p[0] < 0x80)
    return 1;
  if ((p[0] & 0xE0) == 0xC0)
    return 2;
  if ((p[0] & 0xF0) == 0xE0)
    return 3;
  if ((p[0] & 0xF8) == 0xF0)
    return 4;
  return 1;
}

// Measures the pixel width of the first `bytes` bytes of `text`.
using MeasureFn = int (*)(const char *text, size_t bytes, void *context);

// Longest UTF-8 prefix of `text` whose measured width is <= max_px.
// Never splits a multi-byte character.
inline size_t FitPrefixBytes(const char *text, size_t max_px, MeasureFn measure,
                             void *context) {
  if (!text || !measure)
    return 0;
  const size_t len = std::strlen(text);
  size_t best = 0;
  size_t n = 0;
  while (n < len) {
    n += Utf8CharLen((const unsigned char *)text + n);
    if (n > len)
      n = len;
    if (measure(text, n, context) > (int)max_px)
      break;
    best = n;
  }
  return best;
}

} // namespace controls_menu_layout
