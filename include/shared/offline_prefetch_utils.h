#pragma once

// R09-OPT-FINAL: pure prefetch planning for Book View and Dual Screen when no
// background worker is available (offline CBZ build). The planner returns at
// most one page per idle pump, forward before backward, and never suggests a
// page outside the chapter or one that is already resident.
// Pure header, host-testable without the 3DS toolchain.

namespace offline_prefetch {

// Book View: the next pair is current+2 (top) and current+3 (bottom).
// Returns the first missing page of that pair, or -1 when nothing is pending.
inline int NextBookViewPairPage(int current, int page_count, bool top_ready,
                                bool partner_ready) {
  if (current < 0 || page_count <= 0)
    return -1;
  const int top = current + 2;
  const int partner = current + 3;
  if (top < page_count && !top_ready)
    return top;
  if (partner < page_count && !partner_ready)
    return partner;
  return -1;
}

// Dual Screen: keep one page ahead and one page behind for instant turns.
// Forward is preferred; a page already resident is skipped.
inline int NextDualPage(int current, int page_count, bool next_ready,
                        bool prev_ready) {
  if (current < 0 || page_count <= 0)
    return -1;
  const int next = current + 1;
  const int prev = current - 1;
  if (next < page_count && !next_ready)
    return next;
  if (prev >= 0 && !prev_ready)
    return prev;
  return -1;
}

} // namespace offline_prefetch
