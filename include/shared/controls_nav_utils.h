#pragma once

// R09-OPT-FINAL: pure navigation step for the custom-controls list.
//
// Up and Left select the previous action; Down and Right select the next
// action. At most one step is produced per frame, even when several keys of
// the same direction arrive together or both directions are pressed at once.
// Pure header, host-testable without the 3DS toolchain.

#include <stdint.h>

namespace controls_nav_utils {

enum Step {
  STEP_NONE = 0,
  STEP_PREV = -1,
  STEP_NEXT = 1,
};

inline int ResolveStep(uint32_t keys, uint32_t up_keys, uint32_t down_keys,
                       uint32_t left_keys, uint32_t right_keys) {
  const bool prev = (keys & (up_keys | left_keys)) != 0;
  const bool next = (keys & (down_keys | right_keys)) != 0;
  // Opposite directions in the same frame cancel instead of moving twice or
  // fighting over the selection.
  if (prev == next)
    return STEP_NONE;
  return prev ? STEP_PREV : STEP_NEXT;
}

} // namespace controls_nav_utils
