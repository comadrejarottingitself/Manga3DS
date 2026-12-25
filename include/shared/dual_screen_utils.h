#pragma once

// R09-FINAL: pure geometry for Dual Screen reading mode.
//
// One manga page is extended across both physical screens while the console
// is held in landscape (top screen above bottom screen). The top screen is
// 400x240 and the bottom screen is 320x240. To keep a single uniform scale
// (no stretch, no crop) the usable width is the narrower screen (320 px),
// centered on the wider top screen. A small overlap band is shown on both
// screens around the hinge so content near the physical separation is not
// split or lost.
//
// Pure header, host-testable without the 3DS toolchain.

#include <algorithm>
#include <cmath>

namespace dual_screen_utils {

struct Geometry {
  int top_w, top_h;
  int bottom_w, bottom_h;
  int usable_w;
  int top_x;
  int bottom_x;
  int overlap;
  int virtual_w;
  int virtual_h;
};

struct Slice {
  bool visible;
  float page_left;
  float page_top;
  float page_width;
  float page_height;
  int x, y, w, h; // destination rect in that screen's logical pixels
  Slice()
      : visible(false), page_left(0), page_top(0), page_width(0),
        page_height(0), x(0), y(0), w(0), h(0) {}
};

inline Geometry ComputeGeometry(int top_w, int top_h, int bottom_w,
                                int bottom_h) {
  Geometry g = {};
  g.top_w = std::max(1, top_w);
  g.top_h = std::max(1, top_h);
  g.bottom_w = std::max(1, bottom_w);
  g.bottom_h = std::max(1, bottom_h);
  g.usable_w = std::min(g.top_w, g.bottom_w);
  g.top_x = (g.top_w - g.usable_w) / 2;
  g.bottom_x = (g.bottom_w - g.usable_w) / 2;
  // 16 logical pixels at 320 wide (~2.5 mm on the 3DS panel) bridge the
  // physical hinge separation without wasting meaningful page area.
  g.overlap = std::min(16, std::min(g.top_h, g.bottom_h) / 8);
  if (g.overlap < 0)
    g.overlap = 0;
  g.virtual_w = g.usable_w;
  g.virtual_h = g.top_h + g.bottom_h - g.overlap;
  return g;
}

inline float Clamp01(float v) {
  return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

inline float ClampCenter(float center, float span) {
  const float half = span * 0.5f;
  if (span >= 1.0f)
    return 0.5f;
  if (center < half)
    return half;
  if (center > 1.0f - half)
    return 1.0f - half;
  return center;
}

// Compute the visible source crop for each screen.
// page_w/page_h are the page's original aspect dimensions (only the ratio is
// used). zoom follows the reader zoom presets (1.0 = full page fit into the
// combined virtual canvas). center_x/center_y are normalized page centers.
// out[0] = top screen slice, out[1] = bottom screen slice.
inline bool ComputeSlices(const Geometry &g, int page_w, int page_h,
                          float zoom, float center_x, float center_y,
                          Slice out[2]) {
  out[0] = Slice();
  out[1] = Slice();
  if (page_w <= 0 || page_h <= 0 || zoom <= 0.0f || g.virtual_w <= 0 ||
      g.virtual_h <= 0)
    return false;

  // Visible normalized page rect (same rule as the single-screen viewer).
  float vis_left = 0.0f, vis_top = 0.0f, vis_w = 1.0f, vis_h = 1.0f;
  if (zoom > 1.0f) {
    const float fit = std::min((float)g.virtual_w / (float)page_w,
                               (float)g.virtual_h / (float)page_h);
    if (fit <= 0.0f)
      return false;
    const float visible_page_w =
        std::min((float)page_w, (float)g.virtual_w / (fit * zoom));
    const float visible_page_h =
        std::min((float)page_h, (float)g.virtual_h / (fit * zoom));
    vis_w = Clamp01(visible_page_w / (float)page_w);
    vis_h = Clamp01(visible_page_h / (float)page_h);
    const float cx = ClampCenter(center_x, vis_w);
    const float cy = ClampCenter(center_y, vis_h);
    vis_left = cx - vis_w * 0.5f;
    vis_top = cy - vis_h * 0.5f;
  }

  // Uniform contain fit of the visible crop inside the virtual canvas.
  const float crop_w = vis_w * (float)page_w;
  const float crop_h = vis_h * (float)page_h;
  const float scale = std::min((float)g.virtual_w / crop_w,
                               (float)g.virtual_h / crop_h);
  const float place_w = crop_w * scale;
  const float place_h = crop_h * scale;
  const float place_x = ((float)g.virtual_w - place_w) * 0.5f;
  const float place_y = ((float)g.virtual_h - place_h) * 0.5f;

  auto fill = [&](int virtual_y0, int screen_h, int screen_x_off, int screen_w,
                  Slice &s) {
    const float slice_top = (float)virtual_y0;
    const float slice_bottom = slice_top + (float)screen_h;
    const float clamp_left = std::max(place_x, 0.0f);
    const float clamp_right = std::min(place_x + place_w, (float)g.virtual_w);
    const float clamp_top = std::max(place_y, slice_top);
    const float clamp_bottom =
        std::min(place_y + place_h, slice_bottom);
    if (clamp_right - clamp_left <= 0.01f ||
        clamp_bottom - clamp_top <= 0.01f)
      return;

    int dx = screen_x_off + (int)std::floor(clamp_left + 0.0001f);
    int dy = (int)std::floor(clamp_top - slice_top + 0.0001f);
    int dx2 = screen_x_off + (int)std::ceil(clamp_right - 0.0001f);
    int dy2 = (int)std::ceil(clamp_bottom - slice_top - 0.0001f);
    // Clamp to the physical screen bounds.
    dx = std::max(screen_x_off, std::min(screen_x_off + g.virtual_w, dx));
    dx2 = std::max(dx, std::min(screen_x_off + g.virtual_w, dx2));
    dx = std::max(0, std::min(screen_w, dx));
    dx2 = std::max(dx, std::min(screen_w, dx2));
    dy = std::max(0, std::min(screen_h, dy));
    dy2 = std::max(dy, std::min(screen_h, dy2));
    if (dx2 - dx < 1 || dy2 - dy < 1)
      return;

    const float u0 = (clamp_left - place_x) / place_w;
    const float u1 = (clamp_right - place_x) / place_w;
    const float t0 = (clamp_top - place_y) / place_h;
    const float t1 = (clamp_bottom - place_y) / place_h;
    s.page_left = vis_left + u0 * vis_w;
    s.page_top = vis_top + t0 * vis_h;
    s.page_width = (u1 - u0) * vis_w;
    s.page_height = (t1 - t0) * vis_h;
    s.x = dx;
    s.y = dy;
    s.w = dx2 - dx;
    s.h = dy2 - dy;
    s.visible = true;
  };

  fill(0, g.top_h, g.top_x, g.top_w, out[0]);
  // The bottom screen repeats the last `overlap` virtual rows of the top
  // screen, bridging the hinge.
  fill(g.top_h - g.overlap, g.bottom_h, g.bottom_x, g.bottom_w, out[1]);
  return out[0].visible || out[1].visible;
}

} // namespace dual_screen_utils
