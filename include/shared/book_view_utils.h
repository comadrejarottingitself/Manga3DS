#pragma once

// R09-BOOKVIEW: pure pair geometry for the experimental Book View.
//
// Book View holds the console turned 90 degrees and shows two consecutive
// pages: the first page on the top screen (right page) and the second page on
// the bottom screen (left page), so reading order is right to left.
// Pure header, host-testable without the 3DS toolchain.

namespace book_view_utils {

struct Pair {
  int first;       // page index shown on the top screen
  int second;      // page index shown on the bottom screen, or -1
  bool has_second; // false when the chapter has a single trailing page
};

inline Pair ResolvePair(int current_page, int page_count) {
  Pair pair = {0, -1, false};
  if (page_count <= 0)
    return pair;
  int first = current_page;
  if (first < 0)
    first = 0;
  if (first >= page_count)
    first = page_count - 1;
  pair.first = first;
  if (first + 1 < page_count) {
    pair.second = first + 1;
    pair.has_second = true;
  }
  return pair;
}

// Pair navigation. Returns the unchanged index when the move is impossible,
// so callers can detect a no-op turn at either end of the chapter.
inline int AdvancePair(int current_page, int page_count, int direction) {
  if (page_count <= 0 || direction == 0)
    return current_page;
  int target = current_page + (direction > 0 ? 2 : -2);
  if (target < 0)
    target = 0;
  if (target > page_count - 1)
    target = page_count - 1;
  return target;
}

// True when this page index has a pair partner inside the chapter.
inline bool HasPairPartner(int current_page, int page_count) {
  return current_page >= 0 && current_page + 1 < page_count;
}

} // namespace book_view_utils
