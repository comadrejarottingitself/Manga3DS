// R12-PREPARATION: sprite atlas container and animation data tables.
// Atlas binary (.r12a) layout, little-endian:
//   0  4  magic  "R12A"
//   4  2  version (1)
//   6  2  format  (1 = RGBA4444, 2 bytes/pixel, u16 = A<<12|R<<8|G<<4|B)
//   8  2  width
//  10  2  height
//  12  4  dataBytes (must equal width*height*2)
//  16 .. pixel data (rows top to bottom, columns left to right)
// The engine never allocates while drawing. The atlas bytes are loaded
// once (const ROM/embedded array or caller-provided buffer) and released
// explicitly with Release().
// Pure header: no 3DS dependencies, C++11 compatible.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "memory_budget.h"
#include "pixmap.h"

namespace m3 {
namespace visual {

static const uint16_t kAtlasVersion = 1;
static const uint16_t kAtlasFormatRgba4444 = 1;
static const uint32_t kAtlasHeaderBytes = 16;

enum class MascotState : uint8_t {
  Appear = 0,
  Breathe,
  Blink,
  Talk,
  Greet,
  Read,
  PageTurn,
  Celebrate,
  Surprised,
  Sad,
  Sleep,
  Point,
  Count
};

inline const char *MascotStateName(MascotState s) {
  switch (s) {
  case MascotState::Appear: return "appear";
  case MascotState::Breathe: return "breathe";
  case MascotState::Blink: return "blink";
  case MascotState::Talk: return "talk";
  case MascotState::Greet: return "greet";
  case MascotState::Read: return "read";
  case MascotState::PageTurn: return "page_turn";
  case MascotState::Celebrate: return "celebrate";
  case MascotState::Surprised: return "surprised";
  case MascotState::Sad: return "sad";
  case MascotState::Sleep: return "sleep";
  case MascotState::Point: return "point";
  default: return "unknown";
  }
}

inline bool ParseMascotState(const char *name, MascotState &out) {
  if (!name) return false;
  for (int i = 0; i < (int)MascotState::Count; ++i) {
    const MascotState s = (MascotState)i;
    if (strcmp(name, MascotStateName(s)) == 0) {
      out = s;
      return true;
    }
  }
  return false;
}

inline uint16_t StateBit(MascotState s) {
  return (uint16_t)(1u << (unsigned)s);
}

enum class PlayMode : uint8_t { Loop = 0, Once = 1 };

struct AtlasHeader {
  uint16_t version;
  uint16_t format;
  uint16_t width;
  uint16_t height;
  uint32_t dataBytes;
};

inline uint16_t ReadU16Le(const uint8_t *p) {
  return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
inline uint32_t ReadU32Le(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
         ((uint32_t)p[3] << 24);
}

// Validates the header and total size. Does not allocate.
inline bool ParseAtlasHeader(const uint8_t *bytes, size_t size,
                             AtlasHeader &out) {
  if (!bytes || size < kAtlasHeaderBytes) return false;
  if (bytes[0] != 'R' || bytes[1] != '1' || bytes[2] != '2' || bytes[3] != 'A')
    return false;
  out.version = ReadU16Le(bytes + 4);
  out.format = ReadU16Le(bytes + 6);
  out.width = ReadU16Le(bytes + 8);
  out.height = ReadU16Le(bytes + 10);
  out.dataBytes = ReadU32Le(bytes + 12);
  if (out.version != kAtlasVersion) return false;
  if (out.format != kAtlasFormatRgba4444) return false;
  if (out.width == 0 || out.height == 0) return false;
  if (out.width > kAtlasMaxDimension || out.height > kAtlasMaxDimension)
    return false;
  const uint64_t expected =
      (uint64_t)out.width * (uint64_t)out.height * 2u;
  if ((uint64_t)out.dataBytes != expected) return false;
  if ((uint64_t)size < (uint64_t)kAtlasHeaderBytes + expected) return false;
  return true;
}

inline void UnpackRgba4444(uint16_t px, int &r, int &g, int &b, int &a) {
  r = ((px >> 8) & 0xF) * 17;
  g = ((px >> 4) & 0xF) * 17;
  b = (px & 0xF) * 17;
  a = ((px >> 12) & 0xF) * 17;
}

// Non-owning view over an atlas. All methods are allocation-free.
struct AtlasTexture {
  const uint8_t *bytes;
  size_t size;
  uint16_t width;
  uint16_t height;
  uint32_t dataBytes;
  bool valid;

  AtlasTexture() : bytes(0), size(0), width(0), height(0), dataBytes(0), valid(false) {}

  bool Load(const uint8_t *data, size_t length, bool new3ds) {
    valid = false;
    bytes = 0;
    size = 0;
    width = height = 0;
    dataBytes = 0;
    AtlasHeader h;
    if (!ParseAtlasHeader(data, length, h)) return false;
    const uint64_t total = (uint64_t)kAtlasHeaderBytes + (uint64_t)h.dataBytes;
    if (length < total) return false;
    if (AtlasBytesFor(h.width, h.height, new3ds) == 0) return false;
    bytes = data;
    size = (size_t)total;
    width = h.width;
    height = h.height;
    dataBytes = h.dataBytes;
    valid = true;
    return true;
  }

  // Controlled release: drops the pointer; the caller keeps ownership of the
  // storage (static ROM array or its own buffer).
  void Release() {
    bytes = 0;
    size = 0;
    width = height = 0;
    dataBytes = 0;
    valid = false;
  }

  const uint8_t *PixelData() const {
    return valid ? bytes + kAtlasHeaderBytes : 0;
  }

  bool ReadPixel(int x, int y, int &r, int &g, int &b, int &a) const {
    if (!valid || x < 0 || y < 0 || x >= (int)width || y >= (int)height)
      return false;
    const uint8_t *p = PixelData() + ((size_t)y * (size_t)width + (size_t)x) * 2u;
    UnpackRgba4444(ReadU16Le(p), r, g, b, a);
    return true;
  }
};

// Descriptor tables (normally generated by tools/r12/build_atlas.py and
// emitted as a const C++ header; the definitive mascot will replace only
// these tables and the atlas bytes).
struct SpriteRect {
  uint16_t x, y, w, h;
  int16_t pivotX, pivotY;
};

struct ClipFrame {
  uint16_t sprite;
  uint16_t durationMs;
  int8_t dx, dy;
  uint16_t reserved;
};

struct AnimationClip {
  uint8_t firstFrame;
  uint8_t frameCount;
  PlayMode mode;
  MascotState state;
  MascotState fallback; // Count = none (stay on last frame)
  uint16_t allowedNextMask; // bit (1<<state) allowed by Play()
  uint16_t reserved;
};

struct ClipSet {
  const SpriteRect *sprites;
  uint8_t spriteCount;
  const ClipFrame *frames;
  uint8_t frameCount;
  const AnimationClip *clips;
  uint8_t clipCount;
  uint16_t atlasWidth;
  uint16_t atlasHeight;
  const uint8_t *atlasBytes; // optional embedded atlas
  uint32_t atlasSize;

  ClipSet()
      : sprites(0), spriteCount(0), frames(0), frameCount(0), clips(0),
        clipCount(0), atlasWidth(0), atlasHeight(0), atlasBytes(0),
        atlasSize(0) {}
};

// Validates the descriptor tables against each other and the atlas. Pure.
inline bool ValidateClipSet(const ClipSet &set, bool new3ds) {
  if (!set.sprites || !set.frames || !set.clips) return false;
  if (set.spriteCount == 0 || set.frameCount == 0 || set.clipCount == 0)
    return false;
  if (set.spriteCount > kAtlasMaxSprites) return false;
  if (set.frameCount > kAtlasMaxFrames) return false;
  if (set.clipCount > kAtlasMaxClips) return false;
  if (set.atlasWidth == 0 || set.atlasHeight == 0) return false;
  if (AtlasBytesFor(set.atlasWidth, set.atlasHeight, new3ds) == 0) return false;
  for (int i = 0; i < (int)set.spriteCount; ++i) {
    const SpriteRect &s = set.sprites[i];
    if (s.w == 0 || s.h == 0) return false;
    if ((uint32_t)s.x + s.w > set.atlasWidth) return false;
    if ((uint32_t)s.y + s.h > set.atlasHeight) return false;
  }
  for (int i = 0; i < (int)set.clipCount; ++i) {
    const AnimationClip &c = set.clips[i];
    if (c.frameCount == 0) return false;
    if ((int)c.firstFrame + (int)c.frameCount > (int)set.frameCount)
      return false;
    if ((int)c.state >= (int)MascotState::Count) return false;
    if (c.fallback != MascotState::Count &&
        (int)c.fallback >= (int)MascotState::Count)
      return false;
  }
  for (int i = 0; i < (int)set.frameCount; ++i) {
    const ClipFrame &f = set.frames[i];
    if (f.sprite >= set.spriteCount) return false;
    if (f.durationMs == 0) return false;
  }
  return true;
}

inline const AnimationClip *FindClip(const ClipSet &set, MascotState state) {
  for (int i = 0; i < (int)set.clipCount; ++i)
    if (set.clips[i].state == state) return &set.clips[i];
  return 0;
}

} // namespace visual
} // namespace m3
