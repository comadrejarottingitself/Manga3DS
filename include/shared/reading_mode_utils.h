#pragma once

// R09-FINAL: reading-mode selector states.
//
// The selector always offers all four modes, with or without an open book.
// Normal and Book View use the portrait geometry; Landscape and Dual Screen
// use the landscape geometry. Book View and Dual Screen are stored
// preferences and apply only to CBZ books (including the six online providers,
// which are virtual CBZ archives). Other formats keep the normal layout
// temporarily and the preference stays saved.
// Pure header, host-testable without the 3DS toolchain.

namespace reading_mode_utils {

enum Mode {
  MODE_VERTICAL = 0,    // Normal: portrait, single page fit to the screen
  MODE_HORIZONTAL = 1,  // Landscape: single page fit to the landscape screen
  MODE_BOOK_VIEW = 2,   // Book View: portrait, two pages across both screens
  MODE_DUAL_SCREEN = 3  // Dual Screen: landscape, one page across both screens
};

// State derived from the current app flags.
inline Mode Current(bool landscape, bool book_view, bool dual_screen = false) {
  if (landscape)
    return dual_screen ? MODE_DUAL_SCREEN : MODE_HORIZONTAL;
  return book_view ? MODE_BOOK_VIEW : MODE_VERTICAL;
}

// Cycle order: Normal -> Landscape -> Book View -> Dual Screen -> Normal.
inline Mode Next(Mode mode) {
  switch (mode) {
  case MODE_VERTICAL:
    return MODE_HORIZONTAL;
  case MODE_HORIZONTAL:
    return MODE_BOOK_VIEW;
  case MODE_BOOK_VIEW:
    return MODE_DUAL_SCREEN;
  default:
    return MODE_VERTICAL;
  }
}

// Book View and Dual Screen are the optional experimental reading modes.
inline bool UsesBookView(Mode mode) { return mode == MODE_BOOK_VIEW; }
inline bool UsesDualScreen(Mode mode) { return mode == MODE_DUAL_SCREEN; }

// Landscape and Dual Screen turn the console to landscape.
inline bool UsesLandscape(Mode mode) {
  return mode == MODE_HORIZONTAL || mode == MODE_DUAL_SCREEN;
}

} // namespace reading_mode_utils
