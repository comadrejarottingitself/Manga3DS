// R12-PREPARATION: dynamic background derived from the selected cover.
// Reuses the existing cover thumbnail cache (92x130 RGB888, already in RAM).
// No extra network download, no per-frame blur: a small tile (16x10) is
// computed once per cover, then upscaled with nearest neighbour while
// drawing. Transitions cross-fade two precomputed tiles. Falls back to a
// static editorial gradient when there is no cover.
// Pure header: no 3DS dependencies, C++11 compatible, no per-frame allocs.
#pragma once

#include <stdint.h>
#include <string.h>
#include "pixmap.h"
#include "theme.h"
#include "sprite_atlas.h" // ReadU16Le not needed but keeps conventions

namespace m3 {
namespace visual {

struct BgConfig {
  int dim;                // 0..200 darkening applied to cover colors
  int tintStrength;       // 0..255 crimson editorial tint mix
  uint16_t transitionMs;  // 0..1000 cross-fade duration (light)
  bool enabled;

  BgConfig() : dim(140), tintStrength(40), transitionMs(180), enabled(false) {}
  void Clamp() {
    if (dim < 0) dim = 0;
    if (dim > 200) dim = 200;
    if (tintStrength < 0) tintStrength = 0;
    if (tintStrength > 255) tintStrength = 255;
    if (transitionMs > 1000) transitionMs = 1000;
  }
};

// Tile dimensions chosen to be cheap to sample and upscale:
// ~16x10 for a 5:3 screen, 4:3 uses a centre crop of the same tile.
static const int kBgTileW = 16;
static const int kBgTileH = 10;

struct BgTile {
  Color pixels[kBgTileW * kBgTileH];
  bool hasCover;
  uint64_t sourceId; // stable id of the cover source (e.g. FNV hash of URL)
  BgTile() : hasCover(false), sourceId(0) { memset(pixels, 0, sizeof(pixels)); }
};

// Builds a background tile from an RGB888 cover buffer (any positive size).
// Center-crops to the tile aspect (16:10). Darkens and tints once.
// Returns false if the cover is invalid; the tile then becomes the fallback.
inline bool BuildBgTile(const uint8_t *rgb, int w, int h, uint64_t sourceId,
                        const BgConfig &cfg, const Theme &theme, BgTile &out) {
  out.hasCover = false;
  out.sourceId = sourceId;
  const int dim = cfg.dim < 0 ? 0 : (cfg.dim > 200 ? 200 : cfg.dim);
  const int keep = 255 - dim; // brightness factor
  if (rgb && w > 0 && h > 0) {
    // Source rect that matches the tile aspect (16:10 = 1.6).
    int sw = w;
    int sh = (w * kBgTileH) / kBgTileW;
    if (sh > h) {
      sh = h;
      sw = (h * kBgTileW) / kBgTileH;
    }
    if (sw < 1) sw = 1;
    if (sh < 1) sh = 1;
    const int sx0 = (w - sw) / 2;
    const int sy0 = (h - sh) / 2;
    const Palette &p = theme.palette;
    const int tint = cfg.tintStrength < 0 ? 0 : (cfg.tintStrength > 255 ? 255 : cfg.tintStrength);
    const int invTint = 255 - tint;
    for (int ty = 0; ty < kBgTileH; ++ty) {
      const int sy = sy0 + (ty * sh + sh / 2) / kBgTileH;
      for (int tx = 0; tx < kBgTileW; ++tx) {
        const int sx = sx0 + (tx * sw + sw / 2) / kBgTileW;
        const size_t idx = ((size_t)sy * (size_t)w + (size_t)sx) * 3u;
        const int r = rgb[idx], g = rgb[idx + 1], b = rgb[idx + 2];
        // Editorial tint: mix toward crimson before darkening.
        int rr = (r * invTint + RgbR(p.crimson) * tint) / 255;
        int gg = (g * invTint + RgbG(p.crimson) * tint) / 255;
        int bb = (b * invTint + RgbB(p.crimson) * tint) / 255;
        // Darken once (never per frame).
        rr = rr * keep / 255;
        gg = gg * keep / 255;
        bb = bb * keep / 255;
        out.pixels[ty * kBgTileW + tx] = Rgb(rr, gg, bb);
      }
    }
    out.hasCover = true;
    return true;
  }
  // Static alternative: deep black with a subtle vertical gradient derived
  // from the theme (no cover required).
  const Palette &p = theme.palette;
  for (int ty = 0; ty < kBgTileH; ++ty) {
    const int f = 255 - (ty * 70) / (kBgTileH - 1); // slightly darker at bottom
    for (int tx = 0; tx < kBgTileW; ++tx) {
      const int g = (tx * 12) / kBgTileW; // subtle horizontal falloff
      const Color c = Rgb(RgbR(p.ink) * f / 255 + g / 4,
                          RgbG(p.ink) * f / 255 + g / 6,
                          RgbB(p.ink) * f / 255 + g / 4);
      out.pixels[ty * kBgTileW + tx] = c;
    }
  }
  return false;
}

// Small LRU-like cache of prepared tiles (no STL containers at runtime on
// device; fixed array). 4 entries, ~640 bytes per entry.
static const int kBgCacheSlots = 4;
struct BgCache {
  BgTile slots[kBgCacheSlots];
  uint8_t count;
  uint8_t nextEvict;
  uint32_t hits;
  uint32_t misses;
  BgCache() : count(0), nextEvict(0), hits(0), misses(0) {}

  void Clear() {
    count = 0;
    nextEvict = 0;
    hits = misses = 0;
  }

  // Returns cached tile for sourceId or builds it once from the cover.
  // The cover buffer is the existing cache entry, never a new download.
  const BgTile &GetOrBuild(uint64_t sourceId, const uint8_t *rgb, int w,
                           int h, const BgConfig &cfg, const Theme &theme) {
    for (int i = 0; i < (int)count; ++i) {
      if (slots[i].sourceId == sourceId) {
        ++hits;
        return slots[i];
      }
    }
    ++misses;
    int slot = (int)count;
    if (slot >= kBgCacheSlots) {
      slot = (int)nextEvict;
      nextEvict = (uint8_t)((nextEvict + 1) % kBgCacheSlots);
    } else {
      ++count;
    }
    BuildBgTile(rgb, w, h, sourceId, cfg, theme, slots[slot]);
    return slots[slot];
  }

  uint32_t Bytes() const {
    return (uint32_t)kBgCacheSlots * (uint32_t)sizeof(BgTile);
  }
};

class DynamicBackground {
 public:
  DynamicBackground()
      : active_(false), hasCurrent_(false), hasNext_(false),
        transitionActive_(false), transitionStartMs_(0),
        transitionMs_(0), lastNowMs_(0), cache_() {}

  void Init(const BgConfig &cfg, uint32_t nowMs) {
    cfg_ = cfg;
    cfg_.Clamp();
    nowMs_ = nowMs;
    lastNowMs_ = nowMs;
    active_ = cfg_.enabled;
    hasCurrent_ = false;
    hasNext_ = false;
    transitionActive_ = false;
    cache_.Clear();
    BuildBgTile(0, 0, 0, 0, cfg_, ThemeFor(ThemeId::Legacy), current_);
  }

  void SetConfig(const BgConfig &cfg) {
    cfg_ = cfg;
    cfg_.Clamp();
    active_ = cfg_.enabled;
  }
  const BgConfig &Config() const { return cfg_; }
  bool Enabled() const { return active_; }
  void SetEnabled(bool on) { active_ = on; }

  // Selects a cover. coverKey identifies the cover (e.g. hash of URL).
  // rgb/w/h must come from the existing cover cache; if null/empty the
  // static fallback is used. Reuses cache entries when navigating back.
  void SetCover(uint64_t coverKey, const uint8_t *rgb, int w, int h,
                const Theme &theme, uint32_t nowMs, bool animate = true) {
    nowMs_ = nowMs;
    lastNowMs_ = nowMs;
    BgConfig buildCfg = cfg_;
    // When disabled, still prepare the current tile lazily on draw, but skip
    // transitions to avoid work.
    if (!active_) animate = false;
    const BgTile &next = cache_.GetOrBuild(
        rgb ? coverKey : 0, rgb, w, h, buildCfg, theme);
    if (!hasCurrent_) {
      current_ = next;
      hasCurrent_ = true;
      hasNext_ = false;
      transitionActive_ = false;
      return;
    }
    if (next.sourceId == current_.sourceId &&
        next.hasCover == current_.hasCover) {
      return; // unchanged selection: no transition, no recompute
    }
    if (!animate || cfg_.transitionMs == 0) {
      current_ = next;
      hasNext_ = false;
      transitionActive_ = false;
      return;
    }
    next_ = next;
    hasNext_ = true;
    transitionActive_ = true;
    transitionStartMs_ = nowMs;
    transitionMs_ = cfg_.transitionMs;
  }

  // Forces the static fallback (no cover available).
  void UseStaticFallback(const Theme &theme, uint32_t nowMs) {
    SetCover(0, 0, 0, 0, theme, nowMs, false);
  }

  void Update(uint32_t nowMs) {
    nowMs_ = nowMs;
    lastNowMs_ = nowMs;
    if (!transitionActive_) return;
    const uint32_t elapsed = nowMs >= transitionStartMs_ ? nowMs - transitionStartMs_ : 0;
    if (elapsed >= transitionMs_) {
      current_ = next_;
      hasNext_ = false;
      transitionActive_ = false;
    }
  }

  bool InTransition() const { return transitionActive_; }
  bool HasCover() const { return hasCurrent_ && current_.hasCover; }
  uint64_t CurrentSourceId() const { return current_.sourceId; }
  uint32_t CacheHits() const { return cache_.hits; }
  uint32_t CacheMisses() const { return cache_.misses; }
  uint32_t CacheBytes() const { return cache_.Bytes(); }
  bool Valid() const { return !active_ || hasCurrent_; }

  // Draws the background into a rectangle of the sink. Upscales the small
  // tile with nearest neighbour; during a transition blends current/next
  // using integer math. No blur, no allocation, no I/O.
  template <typename Sink>
  void Draw(Sink &sink, int x, int y, int w, int h, const Theme &theme) const {
    if (w <= 0 || h <= 0) return;
    if (!active_) return;
    if (!hasCurrent_) {
      FillFallback(sink, x, y, w, h, theme);
      return;
    }
    int mix = 0; // 0 = current, 255 = next
    if (transitionActive_ && hasNext_) {
      const uint32_t elapsed = nowMs_ >= transitionStartMs_ ? nowMs_ - transitionStartMs_ : 0;
      mix = transitionMs_ > 0 ? (int)((elapsed * 255u) / transitionMs_) : 255;
      if (mix > 255) mix = 255;
    }
    const Palette &p = theme.palette;
    const int scrimR = RgbR(p.scrim), scrimG = RgbG(p.scrim), scrimB = RgbB(p.scrim);
    for (int j = 0; j < h; ++j) {
      const int ty = (j * kBgTileH) / h;
      // Legibility gradient: darker toward the bottom (text zone).
      const int grad = 235 - (j * 70) / (h > 1 ? h - 1 : 1); // 235..165
      for (int i = 0; i < w; ++i) {
        const int tx = (i * kBgTileW) / w;
        const int idx = ty * kBgTileW + tx;
        const Color c0 = current_.pixels[idx];
        int r, g, b;
        if (mix > 0 && hasNext_) {
          const Color c1 = next_.pixels[idx];
          r = (RgbR(c0) * (255 - mix) + RgbR(c1) * mix) / 255;
          g = (RgbG(c0) * (255 - mix) + RgbG(c1) * mix) / 255;
          b = (RgbB(c0) * (255 - mix) + RgbB(c1) * mix) / 255;
        } else {
          r = RgbR(c0);
          g = RgbG(c0);
          b = RgbB(c0);
        }
        // Final scrim mix capped low enough to keep ivory text readable.
        r = (r * grad + scrimR * (255 - grad)) / 255;
        g = (g * grad + scrimG * (255 - grad)) / 255;
        b = (b * grad + scrimB * (255 - grad)) / 255;
        sink.Pixel(x + i, y + j, Rgb(r, g, b));
      }
    }
  }

  // Convenience overload using sink dimensions.
  template <typename Sink>
  void Draw(Sink &sink, const Theme &theme) const {
    Draw(sink, 0, 0, sink.Width(), sink.Height(), theme);
  }

 private:
  template <typename Sink>
  static void FillFallback(Sink &sink, int x, int y, int w, int h,
                           const Theme &theme) {
    const Palette &p = theme.palette;
    for (int j = 0; j < h; ++j) {
      const int f = 255 - (j * 60) / (h > 1 ? h - 1 : 1);
      for (int i = 0; i < w; ++i) {
        const int f2 = f - (i * 12) / (w > 0 ? w : 1);
        sink.Pixel(x + i, y + j,
                   DimRgb(p.ink, f2 < 0 ? 0 : f2));
      }
    }
  }

  BgConfig cfg_;
  bool active_;
  bool hasCurrent_;
  bool hasNext_;
  bool transitionActive_;
  uint32_t transitionStartMs_;
  uint16_t transitionMs_;
  uint32_t nowMs_;
  uint32_t lastNowMs_;
  BgTile current_;
  BgTile next_;
  BgCache cache_;
};

} // namespace visual
} // namespace m3
