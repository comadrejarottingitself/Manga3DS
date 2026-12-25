#pragma once

// R09-FINAL: lightweight main-loop frame statistics.
// Fixed-size histogram, no heap allocation, main thread only. The caller emits
// a log line only once per window so logging never disturbs steady frames.

#include <stdint.h>

namespace frame_stats {

struct Window {
  static const unsigned kMaxMs = 255;
  uint32_t bins[kMaxMs + 1];
  uint32_t frames = 0;
  uint32_t over_max = 0;
  uint32_t over33 = 0;
  uint32_t over50 = 0;
  uint32_t max_ms = 0;
  uint64_t total_ms = 0;

  Window() { Reset(); }

  void Reset() {
    for (unsigned i = 0; i <= kMaxMs; ++i)
      bins[i] = 0;
    frames = 0;
    over_max = 0;
    over33 = 0;
    over50 = 0;
    max_ms = 0;
    total_ms = 0;
  }

  void Add(uint32_t ms) {
    if (ms > kMaxMs)
      bins[kMaxMs]++;
    else
      bins[ms]++;
    ++frames;
    total_ms += ms;
    if (ms > max_ms)
      max_ms = ms;
    if (ms > 33)
      ++over33;
    if (ms > 50)
      ++over50;
    if (ms > kMaxMs)
      ++over_max;
  }

  uint32_t Percentile(unsigned pct) const {
    if (frames == 0)
      return 0;
    const uint64_t target = (uint64_t)frames * (pct > 100 ? 100 : pct);
    uint64_t count = 0;
    for (unsigned i = 0; i <= kMaxMs; ++i) {
      count += bins[i];
      if (count * 100 >= target)
        return i;
    }
    return kMaxMs;
  }

  uint32_t MedianMs() const { return Percentile(50); }
  uint32_t P95Ms() const { return Percentile(95); }

  // Approximate FPS for the window. Uses summed histogram bins: the exact
  // average interval is total_ms / frames (saturated at the 255 ms bin).
  uint32_t FpsX10() const {
    if (total_ms == 0 || frames == 0)
      return 0;
    return (uint32_t)((uint64_t)frames * 10000ULL / total_ms);
  }
};

} // namespace frame_stats
