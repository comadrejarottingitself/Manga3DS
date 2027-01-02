#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>
#include <algorithm>
#if defined(MANGA_NETWORK_BUFFER_TEST)
#include <atomic>
#endif
#if defined(__3DS__) && defined(__arm__)
#include "shared/heap_budget.h"
#endif

namespace network_buffer_guard {
// Existing capacity stays allocated until a successful reallocation.
// Reserve spare heap for decoder/network/UI work on the other thread.
// This is a conservative budget guard, not proof of allocator success.
constexpr uint64_t kSpareHeapBytes = 4ull * 1024ull * 1024ull;
inline bool FitsGrowth(size_t capacity, size_t needed, uint64_t available,
                       bool stringGrowth, size_t cap) {
  if (needed > cap) return false;
  if (needed <= capacity) return true;
  if (capacity > std::numeric_limits<size_t>::max() / 2) return false;
  size_t allocation = std::max(needed, capacity * 2);
  // vector explicitly reserves a bounded capacity. std::string's own
  // geometric growth may exceed the response cap, plus a NUL byte.
  if (!stringGrowth) allocation = std::min(cap, allocation);
  else {
    if (allocation == std::numeric_limits<size_t>::max()) return false;
    ++allocation;
  }
  return available >= kSpareHeapBytes &&
         uint64_t(allocation) <= available - kSpareHeapBytes;
}
#if defined(MANGA_NETWORK_BUFFER_TEST)
inline std::atomic<uint64_t>& TestAvailableBytes() {
  static std::atomic<uint64_t> bytes{std::numeric_limits<uint64_t>::max()};
  return bytes;
}
#endif
inline bool Allow(size_t capacity, size_t needed, size_t cap, bool stringGrowth) {
  if (needed > cap) return false;
  if (needed <= capacity) return true;
#if defined(MANGA_NETWORK_BUFFER_TEST)
  return FitsGrowth(capacity,needed,TestAvailableBytes().load(),stringGrowth,cap);
#elif defined(__3DS__) && defined(__arm__)
  return FitsGrowth(capacity,needed,heap_budget::FreeBytes(),stringGrowth,cap);
#else
  return FitsGrowth(capacity,needed,std::numeric_limits<uint64_t>::max(),stringGrowth,cap);
#endif
}
} // namespace network_buffer_guard
