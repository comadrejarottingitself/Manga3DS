// R12-PREPARATION: memory budget for experimental visual components.
// Conservative limits for Old and New Nintendo 3DS. The software renderer
// used by menus keeps all textures in system RAM (no VRAM, no GPU texture
// upload), so the budgets below cover RAM only.
// Pure header: no 3DS dependencies, C++11 compatible.
#pragma once

#include <stdint.h>

namespace m3 {
namespace visual {

struct MemoryBudget {
  // Decoded sprite atlas in RAM (RGBA4444 = 2 bytes/pixel).
  uint32_t atlasBytes;
  // Dynamic background tiles (4 cache entries + 2 transition slots).
  uint32_t backgroundBytes;
  // Small fixed state / clip tables (compiled-in, counted for clarity).
  uint32_t tablesBytes;
  // Extra runtime reserve for UI strings, widgets, notifications.
  uint32_t uiReserveBytes;
  uint32_t totalBytes; // sum of the above
};

// Old 3DS (and 2DS): tight budget. Total experimental visual extras <= 64 KiB.
inline MemoryBudget BudgetForDevice(bool new3ds) {
  MemoryBudget b;
  if (new3ds) {
    b.atlasBytes = 192u * 1024u;
    b.backgroundBytes = 16u * 1024u;
    b.tablesBytes = 8u * 1024u;
    b.uiReserveBytes = 40u * 1024u;
  } else {
    b.atlasBytes = 48u * 1024u;
    b.backgroundBytes = 8u * 1024u;
    b.tablesBytes = 4u * 1024u;
    b.uiReserveBytes = 4u * 1024u;
  }
  b.totalBytes = b.atlasBytes + b.backgroundBytes + b.tablesBytes +
                 b.uiReserveBytes;
  return b;
}

static const uint32_t kAtlasBytesPerPixelRgba4444 = 2;
static const uint32_t kAtlasMaxDimension = 1024;
static const uint32_t kAtlasMaxSprites = 96;
static const uint32_t kAtlasMaxFrames = 160;
static const uint32_t kAtlasMaxClips = 16;

// Size of decoded atlas for width x height, or 0 if it exceeds the budget.
inline uint32_t AtlasBytesFor(uint32_t w, uint32_t h, bool new3ds) {
  const MemoryBudget b = BudgetForDevice(new3ds);
  if (w == 0 || h == 0 || w > kAtlasMaxDimension || h > kAtlasMaxDimension)
    return 0;
  const uint64_t bytes =
      (uint64_t)w * (uint64_t)h * (uint64_t)kAtlasBytesPerPixelRgba4444;
  if (bytes > b.atlasBytes) return 0;
  return (uint32_t)bytes;
}

inline bool FitsBudget(uint32_t w, uint32_t h, bool new3ds) {
  return AtlasBytesFor(w, h, new3ds) != 0;
}

} // namespace visual
} // namespace m3
