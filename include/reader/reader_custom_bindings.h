#pragma once

#include <stdint.h>

#include "reader/reader_controls.h"

class Prefs;

struct KeyMap;

// Customizable reader key bindings.
//
// This layer overlays the existing scheme tables
// (reader/reader_control_scheme.h). When a custom binding is configured for an
// action it replaces the scheme mask for that action; otherwise the scheme
// default is preserved untouched, so readers that have never been customized
// keep their exact previous behavior.
//
// Physical keys are described independently of the active KeyMap so they can
// be serialized in the prefs file and shown in the settings UI. HOME is never
// a bindable target.

namespace reader_custom_bindings {

enum class CustomReaderAction : uint8_t {
  PAGE_NEXT,           // Página siguiente
  PAGE_PREV,           // Página anterior
  SCROLL_NEXT,         // Desplazamiento adelante
  SCROLL_PREV,         // Desplazamiento atrás
  ZOOM_IN,             // Zoom +
  ZOOM_OUT,            // Zoom -
  READING_MODE,        // Cambio de modo de lectura
  READER_MENU,         // Menú del lector
  CHAPTER_NEXT,        // Capítulo siguiente
  CHAPTER_PREV,        // Capítulo anterior
  EXIT_READER,         // Salida del lector (siempre debe quedar asignado)
  COUNT
};

// Physical key a single action can be bound to.
enum class PhysKey : uint8_t {
  KEY_A,
  KEY_B,
  KEY_X,
  KEY_Y,
  KEY_L,
  KEY_R,
  KEY_ZL,
  KEY_ZR,
  KEY_START,
  KEY_SELECT,
  KEY_DUP,
  KEY_DDOWN,
  KEY_DLEFT,
  KEY_DRIGHT,
  KEY_CPAD_UP,      // analógico (Circle Pad)
  KEY_CPAD_DOWN,    // analógico
  KEY_CPAD_LEFT,    // analógico
  KEY_CPAD_RIGHT,   // analógico
  KEY_CSTICK_UP,    // analógico (New 3DS)
  KEY_CSTICK_DOWN,  // analógico
  KEY_CSTICK_LEFT,  // analógico
  KEY_CSTICK_RIGHT, // analógico
  KEY_NONE,         // sin asignación propia: se usa el esquema por defecto
  COUNT
};

// Binding for every customizable action. KEY_NONE means "use scheme default".
struct CustomBindings {
  PhysKey keys[static_cast<uint8_t>(CustomReaderAction::COUNT)];
};

// Default persisted state: every action uses the scheme default.
inline CustomBindings DefaultBindings() {
  CustomBindings b;
  for (unsigned i = 0; i < static_cast<uint8_t>(CustomReaderAction::COUNT); ++i)
    b.keys[i] = PhysKey::KEY_NONE;
  return b;
}

// Binding suggested when the user first customizes an action (single key,
// chosen not to conflict with the other defaults).
inline PhysKey SuggestedKey(CustomReaderAction action) {
  switch (action) {
  case CustomReaderAction::PAGE_NEXT: return PhysKey::KEY_A;
  case CustomReaderAction::PAGE_PREV: return PhysKey::KEY_B;
  case CustomReaderAction::SCROLL_NEXT: return PhysKey::KEY_DDOWN;
  case CustomReaderAction::SCROLL_PREV: return PhysKey::KEY_DUP;
  case CustomReaderAction::ZOOM_IN: return PhysKey::KEY_X;
  case CustomReaderAction::ZOOM_OUT: return PhysKey::KEY_Y;
  case CustomReaderAction::READING_MODE: return PhysKey::KEY_SELECT;
  case CustomReaderAction::READER_MENU: return PhysKey::KEY_START;
  case CustomReaderAction::CHAPTER_NEXT: return PhysKey::KEY_R;
  case CustomReaderAction::CHAPTER_PREV: return PhysKey::KEY_L;
  case CustomReaderAction::EXIT_READER: return PhysKey::KEY_START;
  default: return PhysKey::KEY_NONE;
  }
}

// Exit action index; the reader must always keep this bound to a non-HOME key.
inline CustomReaderAction ExitAction() { return CustomReaderAction::EXIT_READER; }

inline bool IsAnalog(PhysKey key) {
  switch (key) {
  case PhysKey::KEY_CPAD_UP:
  case PhysKey::KEY_CPAD_DOWN:
  case PhysKey::KEY_CPAD_LEFT:
  case PhysKey::KEY_CPAD_RIGHT:
  case PhysKey::KEY_CSTICK_UP:
  case PhysKey::KEY_CSTICK_DOWN:
  case PhysKey::KEY_CSTICK_LEFT:
  case PhysKey::KEY_CSTICK_RIGHT:
    return true;
  default:
    return false;
  }
}

inline bool IsValidBindTarget(PhysKey key) {
  return key != PhysKey::KEY_NONE && key < PhysKey::COUNT;
}

// Resolve a physical key to the mask bit of the active KeyMap.
template <typename KeyMapT>
uint32_t ResolvePhysKey(PhysKey key, const KeyMapT &km) {
  switch (key) {
  case PhysKey::KEY_A: return km.a;
  case PhysKey::KEY_B: return km.b;
  case PhysKey::KEY_X: return km.x;
  case PhysKey::KEY_Y: return km.y;
  case PhysKey::KEY_L: return km.l;
  case PhysKey::KEY_R: return km.r;
  case PhysKey::KEY_ZL: return km.zl;
  case PhysKey::KEY_ZR: return km.zr;
  case PhysKey::KEY_START: return km.start;
  case PhysKey::KEY_SELECT: return km.select;
  case PhysKey::KEY_DUP: return km.dup;
  case PhysKey::KEY_DDOWN: return km.ddown;
  case PhysKey::KEY_DLEFT: return km.dleft;
  case PhysKey::KEY_DRIGHT: return km.dright;
  case PhysKey::KEY_CPAD_UP: return km.up;
  case PhysKey::KEY_CPAD_DOWN: return km.down;
  case PhysKey::KEY_CPAD_LEFT: return km.left;
  case PhysKey::KEY_CPAD_RIGHT: return km.right;
  case PhysKey::KEY_CSTICK_UP: return km.cstick_up;
  case PhysKey::KEY_CSTICK_DOWN: return km.cstick_down;
  case PhysKey::KEY_CSTICK_LEFT: return km.cstick_left;
  case PhysKey::KEY_CSTICK_RIGHT: return km.cstick_right;
  default: return 0u;
  }
}

// Apply non-None custom bindings over a scheme-built ReaderControls.
// Actions left at KEY_NONE keep their scheme mask. Page-turn overrides also
// adopt the same key as their repeat path matching the key type (digital vs
// analog) to avoid double advances.
template <typename KeyMapT>
void ApplyCustomBindings(ReaderControls &ctrl, const CustomBindings &bindings,
                         const KeyMapT &key) {
  auto apply = [&](CustomReaderAction action, uint32_t ReaderControls::*field) {
    PhysKey binding = bindings.keys[static_cast<uint8_t>(action)];
    if (binding == PhysKey::KEY_NONE)
      return;
    ctrl.*field = ResolvePhysKey(binding, key);
  };
  auto applyPage = [&](CustomReaderAction action,
                       uint32_t ReaderControls::*page_field,
                       uint32_t ReaderControls::*fixed_page_field,
                       uint32_t ReaderControls::*repeat_dpad,
                       uint32_t ReaderControls::*repeat_circle) {
    PhysKey binding = bindings.keys[static_cast<uint8_t>(action)];
    if (binding == PhysKey::KEY_NONE)
      return;
    uint32_t mask = ResolvePhysKey(binding, key);
    ctrl.*page_field = mask;
    // Fixed-layout page turns use their own fields; keep the custom action in
    // sync there too so the same action works in every reading mode.
    ctrl.*fixed_page_field = mask;
    // Only the repeat path matching the key type keeps the custom key. Clear
    // the other path so no stale scheme default keeps paging (and so repeat
    // stays a subset of the page key). This prevents double page advances.
    if (IsAnalog(binding)) {
      ctrl.*repeat_circle = mask;
      ctrl.*repeat_dpad = 0;
    } else {
      ctrl.*repeat_dpad = mask;
      ctrl.*repeat_circle = 0;
    }
  };

  applyPage(CustomReaderAction::PAGE_NEXT, &ReaderControls::page_next,
            &ReaderControls::fixed_page_next,
            &ReaderControls::page_repeat_next_dpad,
            &ReaderControls::page_repeat_next_circle);
  applyPage(CustomReaderAction::PAGE_PREV, &ReaderControls::page_prev,
            &ReaderControls::fixed_page_prev,
            &ReaderControls::page_repeat_prev_dpad,
            &ReaderControls::page_repeat_prev_circle);
  apply(CustomReaderAction::SCROLL_NEXT, &ReaderControls::link_next);
  apply(CustomReaderAction::SCROLL_PREV, &ReaderControls::link_prev);
  apply(CustomReaderAction::ZOOM_IN, &ReaderControls::zoom_in);
  apply(CustomReaderAction::ZOOM_OUT, &ReaderControls::zoom_out);
  apply(CustomReaderAction::READING_MODE, &ReaderControls::reading_mode);
  apply(CustomReaderAction::READER_MENU, &ReaderControls::open_settings);
  apply(CustomReaderAction::CHAPTER_NEXT, &ReaderControls::fixed_chapter_next);
  apply(CustomReaderAction::CHAPTER_PREV, &ReaderControls::fixed_chapter_prev);
  apply(CustomReaderAction::EXIT_READER, &ReaderControls::back_to_library);
}

// Build a CustomBindings snapshot from Prefs (KEY_NONE = scheme default).
template <typename PrefsT>
CustomBindings CustomBindingsFromPrefs(const PrefsT *prefs) {
  CustomBindings b = DefaultBindings();
  if (!prefs)
    return b;
  b.keys[static_cast<uint8_t>(CustomReaderAction::PAGE_NEXT)] =
      prefs->CtrlBinding(CustomReaderAction::PAGE_NEXT);
  b.keys[static_cast<uint8_t>(CustomReaderAction::PAGE_PREV)] =
      prefs->CtrlBinding(CustomReaderAction::PAGE_PREV);
  b.keys[static_cast<uint8_t>(CustomReaderAction::SCROLL_NEXT)] =
      prefs->CtrlBinding(CustomReaderAction::SCROLL_NEXT);
  b.keys[static_cast<uint8_t>(CustomReaderAction::SCROLL_PREV)] =
      prefs->CtrlBinding(CustomReaderAction::SCROLL_PREV);
  b.keys[static_cast<uint8_t>(CustomReaderAction::ZOOM_IN)] =
      prefs->CtrlBinding(CustomReaderAction::ZOOM_IN);
  b.keys[static_cast<uint8_t>(CustomReaderAction::ZOOM_OUT)] =
      prefs->CtrlBinding(CustomReaderAction::ZOOM_OUT);
  b.keys[static_cast<uint8_t>(CustomReaderAction::READING_MODE)] =
      prefs->CtrlBinding(CustomReaderAction::READING_MODE);
  b.keys[static_cast<uint8_t>(CustomReaderAction::READER_MENU)] =
      prefs->CtrlBinding(CustomReaderAction::READER_MENU);
  b.keys[static_cast<uint8_t>(CustomReaderAction::CHAPTER_NEXT)] =
      prefs->CtrlBinding(CustomReaderAction::CHAPTER_NEXT);
  b.keys[static_cast<uint8_t>(CustomReaderAction::CHAPTER_PREV)] =
      prefs->CtrlBinding(CustomReaderAction::CHAPTER_PREV);
  b.keys[static_cast<uint8_t>(CustomReaderAction::EXIT_READER)] =
      prefs->CtrlBinding(CustomReaderAction::EXIT_READER);
  return b;
}

// Map a single-bit input mask back to the physical key that produced it, or
// KEY_NONE when the mask is not exactly one supported physical key.
template <typename KeyMapT>
PhysKey PhysKeyFromMask(uint32_t mask, const KeyMapT &km) {
  if (mask == 0)
    return PhysKey::KEY_NONE;
  // Require exactly one supported physical bit.
  PhysKey matched = PhysKey::KEY_NONE;
  for (unsigned i = 0; i < static_cast<unsigned>(PhysKey::COUNT); ++i) {
    PhysKey candidate = static_cast<PhysKey>(i);
    if (candidate == PhysKey::KEY_NONE)
      continue;
    uint32_t bit = ResolvePhysKey(candidate, km);
    if (bit != 0 && mask == bit) {
      if (matched != PhysKey::KEY_NONE)
        return PhysKey::KEY_NONE; // ambiguous: more than one bit matched
      matched = candidate;
    }
  }
  return matched;
}

// Label of an action. lang: 0 = Spanish, 1 = English, 2 = Russian, 3 = French, 4 = Brazilian Portuguese, 5 = Italian.
// bool still converts to 0/1, so existing callers and tests remain valid.
const char *ActionLabel(CustomReaderAction action, int lang);
// Short name of a physical key. lang: 0 = Spanish, 1 = English, 2 = Russian, 3 = French, 4 = Brazilian Portuguese, 5 = Italian.
const char *PhysKeyName(PhysKey key, int lang);

// Find another action already bound to `key` within `bindings`, or COUNT if
// none. Used for conflict detection (custom overrides only).
inline CustomReaderAction ConflictingAction(const CustomBindings &b,
                                            CustomReaderAction self,
                                            PhysKey key) {
  for (unsigned i = 0; i < static_cast<uint8_t>(CustomReaderAction::COUNT);
       ++i) {
    if (static_cast<CustomReaderAction>(i) == self)
      continue;
    if (b.keys[i] == key)
      return static_cast<CustomReaderAction>(i);
  }
  return CustomReaderAction::COUNT;
}

// Scheme-default mask for each customizable action. Used for conflict
// detection against controls the user has not overridden.
template <typename ReaderControlsT>
inline uint32_t SchemeMaskForAction(const ReaderControlsT &scheme,
                                    CustomReaderAction action) {
  switch (action) {
  case CustomReaderAction::PAGE_NEXT: return scheme.page_next;
  case CustomReaderAction::PAGE_PREV: return scheme.page_prev;
  case CustomReaderAction::SCROLL_NEXT: return scheme.link_next;
  case CustomReaderAction::SCROLL_PREV: return scheme.link_prev;
  case CustomReaderAction::ZOOM_IN: return scheme.zoom_in;
  case CustomReaderAction::ZOOM_OUT: return scheme.zoom_out;
  case CustomReaderAction::READING_MODE: return scheme.reading_mode;
  case CustomReaderAction::READER_MENU: return scheme.open_settings;
  case CustomReaderAction::CHAPTER_NEXT: return scheme.fixed_chapter_next;
  case CustomReaderAction::CHAPTER_PREV: return scheme.fixed_chapter_prev;
  case CustomReaderAction::EXIT_READER: return scheme.back_to_library;
  default: return 0u;
  }
}

// Check if `picked` conflicts with any action other than `self` in the
// effective bindings (custom overrides + scheme defaults). `scheme` holds
// the scheme-built ReaderControls; `key` is the active KeyMap.
template <typename KeyMapT>
CustomReaderAction ConflictingActionEffective(
    const CustomBindings &custom, const ReaderControls &scheme,
    const KeyMapT &key, CustomReaderAction self, PhysKey picked) {
  uint32_t picked_bit = ResolvePhysKey(picked, key);
  if (picked_bit == 0)
    return CustomReaderAction::COUNT;

  for (unsigned i = 0; i < static_cast<unsigned>(CustomReaderAction::COUNT);
       ++i) {
    CustomReaderAction other = static_cast<CustomReaderAction>(i);
    if (other == self)
      continue;

    // Custom override takes precedence.
    if (custom.keys[i] == picked)
      return other;

    // If not overridden, check whether the picked key is part of the scheme
    // default for this action.
    if (custom.keys[i] == PhysKey::KEY_NONE) {
      uint32_t scheme_mask = SchemeMaskForAction(scheme, other);
      if (scheme_mask & picked_bit)
        return other;
    }
  }
  return CustomReaderAction::COUNT;
}

} // namespace reader_custom_bindings
