// R12-PREPARATION: centralized visual identity tokens.
// Default = Legacy (current R11C look). The R12 palette is opt-in and
// provisional; it does not change the current UI by default.
// Pure header: no 3DS dependencies, C++11 compatible.
#pragma once

#include <stdint.h>
#include <stdlib.h>
#include <string>
#include "pixmap.h"

namespace m3 {
namespace visual {

enum class ThemeId : uint8_t { Legacy = 0, EditorialR12 = 1 };

// Direction: deep black, crimson, ivory. Values are provisional and
// reversible (see R12-VISUAL-ARCHITECTURE.md).
struct Palette {
  Color ink;          // main background (deep black)
  Color inkRaised;    // panels / cards
  Color inkLine;      // borders / dividers
  Color crimson;      // primary accent
  Color crimsonBright;
  Color crimsonDim;   // selection background
  Color ivory;        // primary text
  Color ivoryMuted;   // secondary text
  Color success;
  Color warning;
  Color danger;
  Color scrim;        // dark overlay behind dialogs
};

inline Palette LegacyPalette() {
  // Exactly the constants used by include/manga_canvas.inc in R11C.
  Palette p;
  p.ink = 0x060609;
  p.inkRaised = 0x17171E;
  p.inkLine = 0x292831;
  p.crimson = 0xFF3152;
  p.crimsonBright = 0xFF3152;
  p.crimsonDim = 0x36131F;
  p.ivory = 0xFAF8F6;
  p.ivoryMuted = 0xB3B4C0;
  p.success = 0x58E6BF;
  p.warning = 0xE6B450;
  p.danger = 0xFF3152;
  p.scrim = 0x050507;
  return p;
}

inline Palette EditorialR12Palette() {
  Palette p;
  p.ink = 0x07070A;
  p.inkRaised = 0x121116;
  p.inkLine = 0x2A252B;
  p.crimson = 0xB0122C;
  p.crimsonBright = 0xE0243C;
  p.crimsonDim = 0x2E0F18;
  p.ivory = 0xF3EBDD;
  p.ivoryMuted = 0xB8AC9C;
  p.success = 0x7FB69A;
  p.warning = 0xD8A657;
  p.danger = 0xD93A4A;
  p.scrim = 0x040406;
  return p;
}

// Typography: the definitive faces are pending. Roles map to the three
// existing raster fonts (ink::small 15px, ink::large 27px, ink::logo 38px)
// so the visual layer never depends on font files during R12 preparation.
enum class TypeRole : uint8_t {
  Caption = 0, // small
  Body,        // small
  Heading,     // large
  Display,     // large
  Logo,        // logo
  Count
};

struct TypeToken {
  TypeRole role;
  uint8_t fontSlot; // 0=small, 1=large, 2=logo (resolved by adapter)
  int8_t lineHeight;
};

inline TypeToken TypeFor(TypeRole role) {
  TypeToken t;
  t.role = role;
  switch (role) {
  case TypeRole::Heading:
    t.fontSlot = 1;
    t.lineHeight = 31;
    break;
  case TypeRole::Display:
    t.fontSlot = 1;
    t.lineHeight = 33;
    break;
  case TypeRole::Logo:
    t.fontSlot = 2;
    t.lineHeight = 42;
    break;
  case TypeRole::Caption:
    t.fontSlot = 0;
    t.lineHeight = 15;
    break;
  case TypeRole::Body:
  default:
    t.fontSlot = 0;
    t.lineHeight = 19;
    break;
  }
  return t;
}

// 4px spacing grid. Keeps layouts consistent without changing current UI.
enum class Space : uint8_t { Xs = 0, Sm, Md, Lg, Xl, Xxl, Count };
inline int SpacePx(Space s) {
  static const int kGrid[6] = {2, 4, 8, 12, 16, 24};
  const int i = (int)s;
  if (i < 0 || i >= 6) return 0;
  return kGrid[i];
}

struct Theme {
  ThemeId id;
  Palette palette;
  uint8_t selectionBarPx;   // underline / side bar thickness
  uint8_t selectionRadiusPx;
  uint8_t dialogRadiusPx;
  uint8_t progressHeightPx;
  uint8_t navBarHeightPx;
  uint16_t notificationMs;
};

inline Theme ThemeFor(ThemeId id) {
  Theme t;
  t.id = id;
  t.palette = (id == ThemeId::EditorialR12) ? EditorialR12Palette()
                                            : LegacyPalette();
  t.selectionBarPx = 2;
  t.selectionRadiusPx = 6;
  t.dialogRadiusPx = 5;
  t.progressHeightPx = 5;
  t.navBarHeightPx = 29;
  t.notificationMs = 2200;
  return t;
}

inline const char *ThemeName(ThemeId id) {
  return id == ThemeId::EditorialR12 ? "editorial-r12" : "legacy";
}
inline ThemeId ParseThemeId(const std::string &s) {
  if (s == "editorial-r12" || s == "r12" || s == "editorial") {
    return ThemeId::EditorialR12;
  }
  return ThemeId::Legacy;
}

// Runtime visual options. ALL experimental features are off by default.
struct VisualConfig {
  ThemeId theme;
  bool mascotAnimations;     // default false
  bool dynamicBackgrounds;   // default false
  bool tutorialOnFirstRun;   // default false
  bool reducedMotion;        // default false
  int backgroundDim;         // 0..200, default 140
  int mascotScale;           // 1..3, default 2 (pixel-perfect)

  VisualConfig()
      : theme(ThemeId::Legacy),
        mascotAnimations(false),
        dynamicBackgrounds(false),
        tutorialOnFirstRun(false),
        reducedMotion(false),
        backgroundDim(140),
        mascotScale(2) {}
  bool Valid() const {
    return backgroundDim >= 0 && backgroundDim <= 200 &&
           mascotScale >= 1 && mascotScale <= 3;
  }
  void Clamp() {
    if (backgroundDim < 0) backgroundDim = 0;
    if (backgroundDim > 200) backgroundDim = 200;
    if (mascotScale < 1) mascotScale = 1;
    if (mascotScale > 3) mascotScale = 3;
  }
};

// Simple key=value text serialization (new isolated file r12visual.cfg;
// never reads or writes existing Manga3DS settings keys).
inline std::string FormatVisualConfig(const VisualConfig &c) {
  std::string out;
  out += "theme=";
  out += ThemeName(c.theme);
  out += "\nmascot_animations=";
  out += c.mascotAnimations ? "1" : "0";
  out += "\ndynamic_backgrounds=";
  out += c.dynamicBackgrounds ? "1" : "0";
  out += "\ntutorial_first_run=";
  out += c.tutorialOnFirstRun ? "1" : "0";
  out += "\nreduced_motion=";
  out += c.reducedMotion ? "1" : "0";
  out += "\nbackground_dim=";
  out += std::to_string(c.backgroundDim);
  out += "\nmascot_scale=";
  out += std::to_string(c.mascotScale);
  out += "\n";
  return out;
}

inline bool ParseVisualConfig(const std::string &text, VisualConfig &out) {
  VisualConfig tmp;
  size_t pos = 0;
  bool any = false;
  while (pos < text.size()) {
    size_t end = text.find('\n', pos);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(pos, end - pos);
    pos = end + 1;
    if (!line.empty() && line[line.size() - 1] == '\r') {
      line.erase(line.size() - 1);
    }
    if (line.empty() || line[0] == '#') continue;
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = line.substr(0, eq);
    const std::string v = line.substr(eq + 1);
    any = true;
    if (k == "theme") {
      tmp.theme = ParseThemeId(v);
    } else if (k == "mascot_animations") {
      tmp.mascotAnimations = (v == "1" || v == "true");
    } else if (k == "dynamic_backgrounds") {
      tmp.dynamicBackgrounds = (v == "1" || v == "true");
    } else if (k == "tutorial_first_run") {
      tmp.tutorialOnFirstRun = (v == "1" || v == "true");
    } else if (k == "reduced_motion") {
      tmp.reducedMotion = (v == "1" || v == "true");
    } else if (k == "background_dim") {
      tmp.backgroundDim = std::atoi(v.c_str());
    } else if (k == "mascot_scale") {
      tmp.mascotScale = std::atoi(v.c_str());
    }
  }
  tmp.Clamp();
  out = tmp;
  return any;
}

} // namespace visual
} // namespace m3
