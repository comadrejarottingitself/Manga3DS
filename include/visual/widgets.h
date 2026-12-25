// R12-PREPARATION: reusable visual components (pure drawing helpers).
// They draw into any sink that provides Pixel(), BlendPixel(), Width() and
// Height() (see pixmap.h for the host sink, the 3DS demo adapter for the
// framebuffer). Text is always rendered by the caller with the existing ink
// fonts and tr(); these helpers only render surfaces, rules and indicators.
// Pure header: no 3DS dependencies, C++11 compatible, no allocations.
#pragma once

#include <stdint.h>
#include "pixmap.h"
#include "theme.h"
#include "icons.h"

namespace m3 {
namespace visual {

struct Rect {
  int x, y, w, h;
};

inline bool Inside(const Rect &r, int x, int y) {
  return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}
inline Rect Inset(const Rect &r, int d) { return Rect{r.x + d, r.y + d, r.w - 2 * d, r.h - 2 * d}; }
inline Rect ClipRect(const Rect &r, int w, int h) {
  int x0 = r.x < 0 ? 0 : r.x;
  int y0 = r.y < 0 ? 0 : r.y;
  int x1 = r.x + r.w > w ? w : r.x + r.w;
  int y1 = r.y + r.h > h ? h : r.y + r.h;
  if (x1 < x0) x1 = x0;
  if (y1 < y0) y1 = y0;
  return Rect{x0, y0, x1 - x0, y1 - y0};
}

template <typename Sink>
inline void FillRect(Sink &sink, int x, int y, int w, int h, Color color) {
  if (w <= 0 || h <= 0) return;
  for (int j = y; j < y + h; ++j)
    for (int i = x; i < x + w; ++i) sink.Pixel(i, j, color);
}

template <typename Sink>
inline void FillRectAlpha(Sink &sink, int x, int y, int w, int h, Color color,
                          int alpha) {
  if (w <= 0 || h <= 0 || alpha <= 0) return;
  for (int j = y; j < y + h; ++j)
    for (int i = x; i < x + w; ++i) sink.BlendPixel(i, j, color, alpha);
}

// Horizontal inset of a rounded corner row (radius >= 0, row in [0,radius)).
inline int CornerInset(int row, int radius) {
  if (radius <= 0 || row >= radius) return 0;
  const int dy = radius - row;
  const int r2 = radius * radius;
  int dx = 0;
  while (dx < radius && (radius - dx) * (radius - dx) + dy * dy > r2) ++dx;
  return dx;
}

// Rounded panel with 1px border. Radius 0 draws a sharp editorial panel.
template <typename Sink>
inline void DrawPanel(Sink &sink, const Rect &r, Color fill, Color border,
                      int radius = 0) {
  if (r.w <= 0 || r.h <= 0) return;
  if (radius <= 0) {
    FillRect(sink, r.x, r.y, r.w, r.h, border);
    if (r.w > 2 && r.h > 2)
      FillRect(sink, r.x + 1, r.y + 1, r.w - 2, r.h - 2, fill);
    return;
  }
  if (radius > r.w / 2) radius = r.w / 2;
  if (radius > r.h / 2) radius = r.h / 2;
  for (int j = 0; j < r.h; ++j) {
    const int edge = j < radius ? radius - 1 - j
                                : (j >= r.h - radius ? j - (r.h - radius) : 0);
    const int inset = CornerInset(edge, radius);
    const int x0 = r.x + inset;
    const int w = r.w - 2 * inset;
    if (w <= 0) continue;
    FillRect(sink, x0, r.y + j, w, 1, border);
    if (w > 2) {
      const int innerInset = (edge == 0 || edge == radius - 1) ? 1 : 0;
      if (j > 0 && j < r.h - 1)
        FillRect(sink, x0 + 1 - innerInset, r.y + j, w - 2 + 2 * innerInset, 1,
                 fill);
    }
  }
}

// Editorial panel: sharp corners, ivory hairline, optional crimson rule at
// the top. This is the R12 default component shape.
template <typename Sink>
inline void DrawEditorialPanel(Sink &sink, const Rect &r, const Theme &theme,
                               bool accentRule) {
  const Palette &p = theme.palette;
  FillRect(sink, r.x, r.y, r.w, r.h, p.inkRaised);
  if (r.w > 0) {
    FillRect(sink, r.x, r.y, r.w, 1, p.inkLine);
    FillRect(sink, r.x, r.y + r.h - 1, r.w, 1, p.inkLine);
  }
  if (r.h > 0) {
    FillRect(sink, r.x, r.y, 1, r.h, p.inkLine);
    FillRect(sink, r.x + r.w - 1, r.y, 1, r.h, p.inkLine);
  }
  if (accentRule && r.w > 16)
    FillRect(sink, r.x + 8, r.y + 6, 24, 2, p.crimson);
}

// Selection indicator: left crimson bar + tinted row + 2px underline.
// Matches the "editorial" direction without touching the current list code.
template <typename Sink>
inline void DrawSelection(Sink &sink, const Rect &r, const Theme &theme,
                          bool selected) {
  const Palette &p = theme.palette;
  if (!selected) return;
  FillRectAlpha(sink, r.x, r.y, r.w, r.h, p.crimsonDim, 255);
  FillRect(sink, r.x, r.y, 3, r.h, p.crimsonBright);
  FillRect(sink, r.x, r.y + r.h - theme.selectionBarPx, r.w,
           theme.selectionBarPx, p.crimson);
}

// Top navigation bar with N items. Each item gets a pill when active and a
// crimson underline. itemCenters receives N x coordinates (optional).
template <typename Sink>
inline void DrawNavBar(Sink &sink, const Rect &r, const Theme &theme,
                       int itemCount, int active, const int *itemCenters) {
  const Palette &p = theme.palette;
  FillRect(sink, r.x, r.y, r.w, r.h, p.inkRaised);
  FillRect(sink, r.x, r.y + r.h - 1, r.w, 1, p.inkLine);
  if (itemCount <= 0) return;
  for (int i = 0; i < itemCount; ++i) {
    const int cx = (itemCenters && itemCenters[i] >= 0)
                       ? itemCenters[i]
                       : r.x + (r.w * (2 * i + 1)) / (2 * itemCount);
    if (i == active) {
      const int pillW = 54;
      const int pillH = r.h - 7 > 10 ? r.h - 7 : 10;
      FillRect(sink, cx - pillW / 2, r.y + 3, pillW, pillH, p.crimsonDim);
      FillRect(sink, cx - 12, r.y + r.h - 3, 24, 2, p.crimson);
    }
  }
}

// Dialog frame: scrim + panel + crimson title rule. The caller draws the
// text and receives the inner content rect.
template <typename Sink>
inline Rect DrawDialogScrim(Sink &sink, int w, int h, const Theme &theme,
                            int alpha = 160) {
  FillRectAlpha(sink, 0, 0, w, h, theme.palette.scrim, alpha);
  return Rect{0, 0, w, h};
}

template <typename Sink>
inline Rect DrawDialogFrame(Sink &sink, const Rect &panel, const Theme &theme) {
  const Palette &p = theme.palette;
  FillRectAlpha(sink, panel.x + 2, panel.y + 3, panel.w, panel.h, 0x000000, 120);
  FillRect(sink, panel.x, panel.y, panel.w, panel.h, p.inkRaised);
  FillRect(sink, panel.x, panel.y, panel.w, 1, p.ivoryMuted);
  FillRect(sink, panel.x, panel.y + panel.h - 1, panel.w, 1, p.inkLine);
  FillRect(sink, panel.x, panel.y, 1, panel.h, p.inkLine);
  FillRect(sink, panel.x + panel.w - 1, panel.y, 1, panel.h, p.inkLine);
  FillRect(sink, panel.x + 12, panel.y + 14, 28, 2, p.crimson);
  return Rect{panel.x + 12, panel.y + 24, panel.w - 24, panel.h - 36};
}

// Progress bar: clamped 0..100, never overflows. Optional 1px ivory tick at
// the fill edge. Height is at least 2.
template <typename Sink>
inline void DrawProgressBar(Sink &sink, int x, int y, int w, int h,
                            int percent, const Theme &theme,
                            bool trackOnly = false) {
  const Palette &p = theme.palette;
  if (w <= 0 || h <= 0) return;
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  FillRect(sink, x, y, w, h, p.inkLine);
  const int innerW = w - 2 > 0 ? w - 2 : 0;
  const int innerH = h - 2 > 0 ? h - 2 : 1;
  if (innerW > 0) FillRect(sink, x + 1, y + 1, innerW, innerH, p.ink);
  if (trackOnly || percent == 0) return;
  int fillW = (innerW * percent + 50) / 100;
  if (fillW < 1) fillW = 1;
  if (fillW > innerW) fillW = innerW;
  FillRect(sink, x + 1, y + 1, fillW, innerH, p.crimson);
  if (fillW > 0 && innerH >= 3)
    FillRect(sink, x + 1, y + 1, fillW, 1, p.crimsonBright);
}

template <typename Sink>
inline void DrawProgressBar(Sink &sink, const Rect &r, int percent,
                            const Theme &theme, bool trackOnly = false) {
  const int h = r.h > 0 ? r.h : theme.progressHeightPx;
  DrawProgressBar(sink, r.x, r.y, r.w, h, percent, theme, trackOnly);
}

// Completion marker: small square with a check glyph (no text needed).
template <typename Sink>
inline void DrawCheckMark(Sink &sink, int x, int y, const Theme &theme,
                          bool done) {
  const Palette &p = theme.palette;
  FillRect(sink, x, y, 11, 11, p.inkLine);
  FillRect(sink, x + 1, y + 1, 9, 9, done ? p.crimsonDim : p.ink);
  if (done) DrawIcon(sink, IconId::Check, x - 2, y - 2, p.ivory, 1);
}

// Notification kind: maps to accent + icon; text drawn by caller.
enum class NoticeKind : uint8_t { Info = 0, Success, Warning, Error };

template <typename Sink>
inline void DrawNotification(Sink &sink, const Rect &r, const Theme &theme,
                             NoticeKind kind) {
  const Palette &p = theme.palette;
  Color accent = p.ivory;
  IconId icon = IconId::Check;
  if (kind == NoticeKind::Info) {
    accent = p.ivoryMuted;
    icon = IconId::Star;
  } else if (kind == NoticeKind::Success) {
    accent = p.success;
    icon = IconId::Check;
  } else if (kind == NoticeKind::Warning) {
    accent = p.warning;
    icon = IconId::Warning;
  } else {
    accent = p.danger;
    icon = IconId::Error;
  }
  FillRect(sink, r.x, r.y, r.w, r.h, p.inkRaised);
  FillRect(sink, r.x, r.y, 3, r.h, accent);
  FillRect(sink, r.x, r.y, r.w, 1, p.inkLine);
  FillRect(sink, r.x, r.y + r.h - 1, r.w, 1, p.inkLine);
  FillRect(sink, r.x + r.w - 1, r.y, 1, r.h, p.inkLine);
  if (r.h >= 18) DrawIcon(sink, icon, r.x + 8, r.y + (r.h - 16) / 2, accent, 1);
}

// Tab / chip used for compact binary switches (e.g. ON/OFF).
template <typename Sink>
inline void DrawToggleChip(Sink &sink, const Rect &r, const Theme &theme,
                           bool on) {
  const Palette &p = theme.palette;
  FillRect(sink, r.x, r.y, r.w, r.h, on ? p.crimsonDim : p.ink);
  FillRect(sink, r.x, r.y, r.w, 1, on ? p.crimson : p.inkLine);
  FillRect(sink, r.x, r.y + r.h - 1, r.w, 1, on ? p.crimson : p.inkLine);
  FillRect(sink, r.x, r.y, 1, r.h, on ? p.crimson : p.inkLine);
  FillRect(sink, r.x + r.w - 1, r.y, 1, r.h, on ? p.crimson : p.inkLine);
}

// Editorial vertical gutter mark: crimson bar + ivory hairline, used at the
// left of headings and chapter rows.
template <typename Sink>
inline void DrawGutterMark(Sink &sink, int x, int y, int h, const Theme &theme) {
  const Palette &p = theme.palette;
  FillRect(sink, x, y, 3, h, p.crimson);
  FillRect(sink, x + 5, y, 1, h, p.inkLine);
}

// Chapter / list row: background + optional progress + selection indicator.
// Text is drawn by the caller inside the returned content rect.
template <typename Sink>
inline Rect DrawListRow(Sink &sink, const Rect &r, const Theme &theme,
                        bool selected, int progressPercent) {
  const Palette &p = theme.palette;
  FillRect(sink, r.x, r.y, r.w, r.h, p.inkRaised);
  if (selected) DrawSelection(sink, r, theme, true);
  if (progressPercent >= 0 && r.h > theme.progressHeightPx + 2) {
    DrawProgressBar(sink, r.x, r.y + r.h - theme.progressHeightPx, r.w,
                    theme.progressHeightPx, progressPercent, theme);
  }
  return Rect{r.x + 12, r.y + 4, r.w - 20,
              r.h - 4 - (progressPercent >= 0 ? theme.progressHeightPx : 0)};
}

// Editorial divider: full-width hairline with an optional short crimson tick.
template <typename Sink>
inline void DrawDivider(Sink &sink, int x, int y, int w, const Theme &theme,
                        bool crimsonTick = false) {
  FillRect(sink, x, y, w, 1, theme.palette.inkLine);
  if (crimsonTick) FillRect(sink, x, y, 16, 1, theme.palette.crimson);
}

} // namespace visual
} // namespace m3
