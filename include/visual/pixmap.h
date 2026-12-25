// R12-PREPARATION: tiny RGB888 software pixmap used by host tests and tools.
// Not used by the 3DS build (the app renders into the libctru framebuffer).
// Header-only, C++11 compatible, no 3DS dependencies.
#pragma once

#include <stdint.h>
#include <string.h>
#include <vector>

namespace m3 {
namespace visual {

// Colors are packed as 0x00RRGGBB (same convention as manga_canvas.inc).
typedef uint32_t Color;

inline Color Rgb(int r, int g, int b) {
  return ((Color)(r & 255) << 16) | ((Color)(g & 255) << 8) | (Color)(b & 255);
}
inline int RgbR(Color c) { return (int)((c >> 16) & 255); }
inline int RgbG(Color c) { return (int)((c >> 8) & 255); }
inline int RgbB(Color c) { return (int)(c & 255); }

inline Color BlendRgb(Color dst, Color src, int alpha) {
  if (alpha <= 0) return dst;
  if (alpha >= 255) return src & 0xFFFFFFu;
  const int inv = 255 - alpha;
  const int r = (RgbR(src) * alpha + RgbR(dst) * inv + 128) / 255;
  const int g = (RgbG(src) * alpha + RgbG(dst) * inv + 128) / 255;
  const int b = (RgbB(src) * alpha + RgbB(dst) * inv + 128) / 255;
  return Rgb(r, g, b);
}

// Darkens a color by factor/255 (255 = unchanged, 0 = black).
inline Color DimRgb(Color c, int factor) {
  if (factor < 0) factor = 0;
  if (factor > 255) factor = 255;
  return Rgb(RgbR(c) * factor / 255, RgbG(c) * factor / 255,
             RgbB(c) * factor / 255);
}

// Integer nearest-neighbour scale (pixel-perfect): source pixel (sx,sy)
// becomes a scale x scale block. No filtering, no allocations.
struct Pixmap {
  int w;
  int h;
  std::vector<Color> data;

  Pixmap() : w(0), h(0) {}
  Pixmap(int width, int height, Color fill = 0)
      : w(width), h(height), data((size_t)width * (size_t)height, fill) {}

  void Reset(int width, int height, Color fill = 0) {
    w = width;
    h = height;
    data.assign((size_t)width * (size_t)height, fill);
  }
  int Width() const { return w; }
  int Height() const { return h; }
  Color At(int x, int y) const {
    if (x < 0 || y < 0 || x >= w || y >= h) return 0;
    return data[(size_t)y * (size_t)w + (size_t)x];
  }
  void Pixel(int x, int y, Color rgb) {
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    data[(size_t)y * (size_t)w + (size_t)x] = rgb & 0xFFFFFFu;
  }
  void BlendPixel(int x, int y, Color rgb, int alpha) {
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    if (alpha <= 0) return;
    Color &d = data[(size_t)y * (size_t)w + (size_t)x];
    d = BlendRgb(d, rgb, alpha);
  }
  void Fill(int x, int y, int width, int height, Color rgb) {
    for (int j = y; j < y + height; ++j)
      for (int i = x; i < x + width; ++i) Pixel(i, j, rgb);
  }
};

// Convert to RGBA4444 (0xRGBA nibbles) for the .r12a atlas format.
inline uint16_t PackRgba4444(int r, int g, int b, int a) {
  const int r4 = (r < 0 ? 0 : r > 255 ? 255 : r) >> 4;
  const int g4 = (g < 0 ? 0 : g > 255 ? 255 : g) >> 4;
  const int b4 = (b < 0 ? 0 : b > 255 ? 255 : b) >> 4;
  const int a4 = (a < 0 ? 0 : a > 255 ? 255 : a) >> 4;
  return (uint16_t)((a4 << 12) | (r4 << 8) | (g4 << 4) | b4);
}

} // namespace visual
} // namespace m3
