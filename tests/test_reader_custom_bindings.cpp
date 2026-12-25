#include <stdint.h>
#include <vector>

#include "reader/reader_controls.h"
#include "reader/reader_control_scheme.h"
#include "reader/reader_custom_bindings.h"
#include "test_assert.h"

using namespace reader_custom_bindings;

// ---- Mock KeyMap with distinct bits for every physical key ----
struct TestKeyMap {
  uint32_t up = 1u << 0, down = 1u << 1, left = 1u << 2, right = 1u << 3;
  uint32_t dup = 1u << 4, ddown = 1u << 5, dleft = 1u << 6, dright = 1u << 7;
  uint32_t a = 1u << 8, b = 1u << 9, x = 1u << 10, y = 1u << 11;
  uint32_t l = 1u << 12, r = 1u << 13, zl = 1u << 14, zr = 1u << 15;
  uint32_t start = 1u << 16, select = 1u << 17;
  uint32_t cstick_up = 1u << 18, cstick_down = 1u << 19;
  uint32_t cstick_left = 1u << 20, cstick_right = 1u << 21;
  uint32_t downrepeat = 1u << 22;
};

// ---- Mock Prefs ----
struct TestPrefs {
  uint8_t ctrl_page_next = (uint8_t)PhysKey::KEY_NONE;
  uint8_t ctrl_page_prev = (uint8_t)PhysKey::KEY_NONE;
  uint8_t ctrl_scroll_next = (uint8_t)PhysKey::KEY_NONE;
  uint8_t ctrl_scroll_prev = (uint8_t)PhysKey::KEY_NONE;
  uint8_t ctrl_zoom_in = (uint8_t)PhysKey::KEY_NONE;
  uint8_t ctrl_zoom_out = (uint8_t)PhysKey::KEY_NONE;
  uint8_t ctrl_reading_mode = (uint8_t)PhysKey::KEY_NONE;
  uint8_t ctrl_reader_menu = (uint8_t)PhysKey::KEY_NONE;
  uint8_t ctrl_chapter_next = (uint8_t)PhysKey::KEY_NONE;
  uint8_t ctrl_chapter_prev = (uint8_t)PhysKey::KEY_NONE;
  uint8_t ctrl_exit_reader = (uint8_t)PhysKey::KEY_NONE;

  PhysKey CtrlBinding(CustomReaderAction action) const {
    uint8_t v = 0;
    switch (action) {
    case CustomReaderAction::PAGE_NEXT: v = ctrl_page_next; break;
    case CustomReaderAction::PAGE_PREV: v = ctrl_page_prev; break;
    case CustomReaderAction::SCROLL_NEXT: v = ctrl_scroll_next; break;
    case CustomReaderAction::SCROLL_PREV: v = ctrl_scroll_prev; break;
    case CustomReaderAction::ZOOM_IN: v = ctrl_zoom_in; break;
    case CustomReaderAction::ZOOM_OUT: v = ctrl_zoom_out; break;
    case CustomReaderAction::READING_MODE: v = ctrl_reading_mode; break;
    case CustomReaderAction::READER_MENU: v = ctrl_reader_menu; break;
    case CustomReaderAction::CHAPTER_NEXT: v = ctrl_chapter_next; break;
    case CustomReaderAction::CHAPTER_PREV: v = ctrl_chapter_prev; break;
    case CustomReaderAction::EXIT_READER: v = ctrl_exit_reader; break;
    default: return PhysKey::KEY_NONE;
    }
    const uint8_t none = (uint8_t)PhysKey::KEY_NONE;
    return (v <= none) ? (PhysKey)v : PhysKey::KEY_NONE;
  }
};

// Helper: Build scheme defaults for conflict testing.
static ReaderControls BuildSchemeDefaults(const TestKeyMap &key, bool landscape) {
  return BuildReaderControls(CONTROL_SCHEME_DEFAULT, landscape, key);
}

// ============================================================
// 1. Default controls - all KEY_NONE means scheme default
// ============================================================
static void TestDefaultControls() {
  CustomBindings b = DefaultBindings();
  for (unsigned i = 0; i < (unsigned)CustomReaderAction::COUNT; ++i) {
    test::ExpectEqU("default binding is KEY_NONE",
                    (unsigned)b.keys[i], (unsigned)PhysKey::KEY_NONE);
  }
  test::ExpectTrue("IsAnalog detects Circle Pad",
                   IsAnalog(PhysKey::KEY_CPAD_UP));
  test::ExpectTrue("IsAnalog detects C-Stick",
                   IsAnalog(PhysKey::KEY_CSTICK_DOWN));
  test::ExpectFalse("IsAnalog rejects digital keys",
                    IsAnalog(PhysKey::KEY_A));
  test::ExpectFalse("IsAnalog rejects KEY_NONE",
                    IsAnalog(PhysKey::KEY_NONE));
}

// ============================================================
// 2. Individual assignment
// ============================================================
static void TestIndividualAssignment() {
  TestKeyMap key;
  CustomBindings b = DefaultBindings();
  b.keys[(unsigned)CustomReaderAction::PAGE_NEXT] = PhysKey::KEY_A;
  b.keys[(unsigned)CustomReaderAction::PAGE_PREV] = PhysKey::KEY_B;

  ReaderControls scheme = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(scheme, b, key);

  test::ExpectEqU("PAGE_NEXT overridden to KEY_A",
                  scheme.page_next, key.a);
  test::ExpectEqU("PAGE_PREV overridden to KEY_B",
                  scheme.page_prev, key.b);
  // Non-overridden actions keep scheme defaults (color_cycle unchanged).
  test::ExpectEqU("color_cycle unchanged", scheme.color_cycle, key.x);
  // Repeat path set correctly for digital key; the other path is cleared so
  // no stale scheme default keeps paging.
  test::ExpectEqU("page_repeat_next_dpad set for digital",
                  scheme.page_repeat_next_dpad, key.a);
  test::ExpectEqU("page_repeat_next_circle cleared for digital",
                  scheme.page_repeat_next_circle, 0u);
  // Fixed-layout page fields follow the same action.
  test::ExpectEqU("fixed_page_next overridden too",
                  scheme.fixed_page_next, key.a);
}

// ============================================================
// 3. Conflict with a control default (scheme default)
// ============================================================
static void TestConflictWithSchemeDefault() {
  TestKeyMap key;
  CustomBindings b = DefaultBindings();
  // Assign D-pad down to PAGE_NEXT. Scheme default for PAGE_PREV includes
  // D-pad up (different key, no conflict). But assign D-pad down to
  // PAGE_NEXT: scheme default for PAGE_NEXT already includes D-pad down.
  // That's not a conflict with another *action*, it's the same action.
  // Real conflict: assign START to PAGE_NEXT. START is scheme default for
  // BACK_TO_LIBRARY (EXIT_READER).
  b.keys[(unsigned)CustomReaderAction::PAGE_NEXT] = PhysKey::KEY_START;

  ReaderControls scheme = BuildSchemeDefaults(key, false);
  // START is scheme default for EXIT_READER (back_to_library).
  // PAGE_NEXT custom override to START should conflict with EXIT_READER.
  CustomReaderAction conflict =
      ConflictingActionEffective(b, scheme, key,
                                 CustomReaderAction::PAGE_NEXT,
                                 PhysKey::KEY_START);
  test::ExpectEq("conflict with EXIT_READER",
                 (int)conflict, (int)CustomReaderAction::EXIT_READER);
}

// ============================================================
// 4. Conflict between custom controls
// ============================================================
static void TestConflictBetweenCustomControls() {
  TestKeyMap key;
  CustomBindings b = DefaultBindings();
  b.keys[(unsigned)CustomReaderAction::PAGE_NEXT] = PhysKey::KEY_X;
  b.keys[(unsigned)CustomReaderAction::ZOOM_IN] = PhysKey::KEY_X;

  ReaderControls scheme = BuildSchemeDefaults(key, false);
  // KEY_X assigned to both PAGE_NEXT and ZOOM_IN. Reassigning ZOOM_IN to
  // KEY_X should conflict with PAGE_NEXT.
  CustomReaderAction conflict =
      ConflictingActionEffective(b, scheme, key,
                                 CustomReaderAction::ZOOM_IN,
                                 PhysKey::KEY_X);
  test::ExpectEq("conflict with PAGE_NEXT",
                 (int)conflict, (int)CustomReaderAction::PAGE_NEXT);
}

// ============================================================
// 5. Swap assignments
// ============================================================
static void TestSwapAssignments() {
  TestKeyMap key;
  CustomBindings b = DefaultBindings();
  b.keys[(unsigned)CustomReaderAction::PAGE_NEXT] = PhysKey::KEY_A;
  b.keys[(unsigned)CustomReaderAction::PAGE_PREV] = PhysKey::KEY_B;

  // Simulate swap: PAGE_NEXT gets KEY_B, PAGE_PREV gets KEY_A.
  PhysKey tmp = b.keys[(unsigned)CustomReaderAction::PAGE_NEXT];
  b.keys[(unsigned)CustomReaderAction::PAGE_NEXT] =
      b.keys[(unsigned)CustomReaderAction::PAGE_PREV];
  b.keys[(unsigned)CustomReaderAction::PAGE_PREV] = tmp;

  ReaderControls scheme = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(scheme, b, key);

  test::ExpectEqU("PAGE_NEXT now KEY_B", scheme.page_next, key.b);
  test::ExpectEqU("PAGE_PREV now KEY_A", scheme.page_prev, key.a);
}

// ============================================================
// 6. Cancellation - bindings unchanged when cancelled
// ============================================================
static void TestCancellation() {
  TestKeyMap key;
  CustomBindings b = DefaultBindings();
  b.keys[(unsigned)CustomReaderAction::PAGE_NEXT] = PhysKey::KEY_A;

  // Apply a binding.
  ReaderControls with_binding = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(with_binding, b, key);

  // Cancel: restore all to KEY_NONE (no custom bindings).
  CustomBindings cancelled = DefaultBindings();
  ReaderControls after = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(after, cancelled, key);

  test::ExpectEqU("PAGE_NEXT back to scheme default after cancel",
                  after.page_next,
                  BuildSchemeDefaults(key, false).page_next);
  // Both should equal the scheme default since cancelled has no overrides.
  test::ExpectEqU("cancelled PAGE_NEXT equals scheme default",
                  after.page_next,
                  BuildSchemeDefaults(key, false).page_next);
}

// ============================================================
// 7. Assignment of button B
// ============================================================
static void TestButtonBAssignment() {
  TestKeyMap key;
  CustomBindings b = DefaultBindings();
  b.keys[(unsigned)CustomReaderAction::EXIT_READER] = PhysKey::KEY_B;

  ReaderControls scheme = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(scheme, b, key);

  test::ExpectEqU("EXIT_READER bound to KEY_B",
                  scheme.back_to_library, key.b);
  test::ExpectTrue("KEY_B is assignable",
                   b.keys[(unsigned)CustomReaderAction::EXIT_READER] ==
                       PhysKey::KEY_B);
}

// ============================================================
// 8. Restoration (all KEY_NONE → scheme defaults)
// ============================================================
static void TestRestoration() {
  TestKeyMap key;
  CustomBindings b = DefaultBindings();
  b.keys[(unsigned)CustomReaderAction::PAGE_NEXT] = PhysKey::KEY_X;
  b.keys[(unsigned)CustomReaderAction::ZOOM_IN] = PhysKey::KEY_Y;

  // Restore: all KEY_NONE
  CustomBindings restored = DefaultBindings();
  ReaderControls scheme = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(scheme, restored, key);

  test::ExpectEqU("PAGE_NEXT restored to scheme default",
                  scheme.page_next,
                  BuildSchemeDefaults(key, false).page_next);
  test::ExpectEqU("ZOOM_IN restored to scheme default",
                  scheme.zoom_in,
                  BuildSchemeDefaults(key, false).zoom_in);
}

// ============================================================
// 9. Persistence - round trip through TestPrefs
// ============================================================
static void TestPersistence() {
  TestKeyMap key;
  TestPrefs prefs;
  prefs.ctrl_page_next = (uint8_t)PhysKey::KEY_R;
  prefs.ctrl_exit_reader = (uint8_t)PhysKey::KEY_SELECT;

  CustomBindings b = CustomBindingsFromPrefs(&prefs);
  test::ExpectEqU("PAGE_NEXT persisted as KEY_R",
                  (unsigned)b.keys[(unsigned)CustomReaderAction::PAGE_NEXT],
                  (unsigned)PhysKey::KEY_R);
  test::ExpectEqU("EXIT_READER persisted as KEY_SELECT",
                  (unsigned)b.keys[(unsigned)CustomReaderAction::EXIT_READER],
                  (unsigned)PhysKey::KEY_SELECT);
  test::ExpectEqU("Other actions are KEY_NONE",
                  (unsigned)b.keys[(unsigned)CustomReaderAction::ZOOM_IN],
                  (unsigned)PhysKey::KEY_NONE);

  // Null prefs → all KEY_NONE
  const TestPrefs *null_prefs = nullptr;
  CustomBindings b_null = CustomBindingsFromPrefs(null_prefs);
  for (unsigned i = 0; i < (unsigned)CustomReaderAction::COUNT; ++i) {
    test::ExpectEqU("null prefs → KEY_NONE",
                    (unsigned)b_null.keys[i], (unsigned)PhysKey::KEY_NONE);
  }
}

// ============================================================
// 10. Corrupt configuration - out-of-range values clamped to KEY_NONE
// ============================================================
static void TestCorruptConfig() {
  TestKeyMap key;
  TestPrefs prefs;
  // Simulate corrupt values (out of PhysKey range)
  prefs.ctrl_page_next = 255; // KEY_NONE is 23, so 255 is invalid
  prefs.ctrl_exit_reader = 200;

  CustomBindings b = CustomBindingsFromPrefs(&prefs);
  test::ExpectEqU("corrupt PAGE_NEXT → KEY_NONE",
                  (unsigned)b.keys[(unsigned)CustomReaderAction::PAGE_NEXT],
                  (unsigned)PhysKey::KEY_NONE);
  test::ExpectEqU("corrupt EXIT_READER → KEY_NONE",
                  (unsigned)b.keys[(unsigned)CustomReaderAction::EXIT_READER],
                  (unsigned)PhysKey::KEY_NONE);
}

// ============================================================
// 11. Repetition without double activations
// ============================================================
static void TestRepetitionNoDouble() {
  TestKeyMap key;
  CustomBindings b = DefaultBindings();

  // Digital key binding: repeat_dpad set to custom key, repeat_circle keeps
// scheme default (not overridden).
  b.keys[(unsigned)CustomReaderAction::PAGE_NEXT] = PhysKey::KEY_A;
  ReaderControls scheme_digital = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(scheme_digital, b, key);

  test::ExpectEqU("digital: page_next overridden",
                  scheme_digital.page_next, key.a);
  test::ExpectEqU("digital: repeat_dpad overridden",
                  scheme_digital.page_repeat_next_dpad, key.a);
  test::ExpectEqU("digital: repeat_circle cleared",
                  scheme_digital.page_repeat_next_circle, 0u);

  // Analog key binding: repeat_circle set to custom key, repeat_dpad keeps
  // scheme default (not overridden).
  CustomBindings b2 = DefaultBindings();
  b2.keys[(unsigned)CustomReaderAction::PAGE_NEXT] = PhysKey::KEY_CPAD_DOWN;
  ReaderControls scheme_analog = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(scheme_analog, b2, key);

  test::ExpectEqU("analog: page_next overridden",
                  scheme_analog.page_next, key.down);
  test::ExpectEqU("analog: repeat_circle overridden",
                  scheme_analog.page_repeat_next_circle, key.down);
  test::ExpectEqU("analog: repeat_dpad cleared",
                  scheme_analog.page_repeat_next_dpad, 0u);
  // The repeat paths must stay a subset of the page keys.
  test::ExpectEqU("analog: repeat is subset of page_next",
                  (scheme_analog.page_repeat_next_dpad |
                   scheme_analog.page_repeat_next_circle) &
                      ~scheme_analog.page_next,
                  0u);
}

// ============================================================
// 12. Button availability by hardware (Old vs New 3DS)
// ============================================================
static void TestHardwareAvailability() {
  // All PhysKey values are declared; C-Stick only works on New 3DS.
  test::ExpectEqU("KEY_COUNT includes all keys",
                  (unsigned)PhysKey::COUNT,
                  (unsigned)PhysKey::KEY_NONE + 1);
  test::ExpectTrue("C-Stick keys exist in enum",
                   (unsigned)PhysKey::KEY_CSTICK_UP <
                       (unsigned)PhysKey::COUNT);
  test::ExpectTrue("Circle Pad keys exist in enum",
                   (unsigned)PhysKey::KEY_CPAD_UP <
                       (unsigned)PhysKey::COUNT);
  test::ExpectTrue("Shoulder keys exist in enum",
                   (unsigned)PhysKey::KEY_ZL < (unsigned)PhysKey::COUNT);
  test::ExpectTrue("ZR key exists in enum",
                   (unsigned)PhysKey::KEY_ZR < (unsigned)PhysKey::COUNT);
}

// ============================================================
// 13. Safe exit preservation - EXIT_READER always has a binding
// ============================================================
static void TestSafeExit() {
  TestKeyMap key;
  CustomBindings b = DefaultBindings();
  // EXIT_READER defaults to KEY_NONE (scheme default = START).
  // Even if user clears all bindings, EXIT_READER uses scheme default.
  b.keys[(unsigned)CustomReaderAction::EXIT_READER] = PhysKey::KEY_NONE;

  ReaderControls scheme = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(scheme, b, key);

  test::ExpectNe("EXIT_READER has a non-zero mask",
                 scheme.back_to_library, 0u);
  test::ExpectEqU("EXIT_READER uses scheme START",
                  scheme.back_to_library, key.start);
}

// ============================================================
// 14. Action-to-function correspondence
// ============================================================
static void TestActionFunctionCorrespondence() {
  TestKeyMap key;
  CustomBindings b = DefaultBindings();
  ReaderControls scheme = BuildSchemeDefaults(key, false);

  // Verify each action maps to a distinct ReaderControls field.
  // PAGE_NEXT → page_next
  b.keys[(unsigned)CustomReaderAction::PAGE_NEXT] = PhysKey::KEY_A;
  ApplyCustomBindings(scheme, b, key);
  test::ExpectEqU("PAGE_NEXT → page_next", scheme.page_next, key.a);

  // PAGE_PREV → page_prev
  CustomBindings b2 = DefaultBindings();
  b2.keys[(unsigned)CustomReaderAction::PAGE_PREV] = PhysKey::KEY_B;
  ReaderControls s2 = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(s2, b2, key);
  test::ExpectEqU("PAGE_PREV → page_prev", s2.page_prev, key.b);

  // SCROLL_NEXT → link_next
  CustomBindings b3 = DefaultBindings();
  b3.keys[(unsigned)CustomReaderAction::SCROLL_NEXT] = PhysKey::KEY_X;
  ReaderControls s3 = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(s3, b3, key);
  test::ExpectEqU("SCROLL_NEXT → link_next", s3.link_next, key.x);

  // SCROLL_PREV → link_prev
  CustomBindings b4 = DefaultBindings();
  b4.keys[(unsigned)CustomReaderAction::SCROLL_PREV] = PhysKey::KEY_Y;
  ReaderControls s4 = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(s4, b4, key);
  test::ExpectEqU("SCROLL_PREV → link_prev", s4.link_prev, key.y);

  // ZOOM_IN → zoom_in
  CustomBindings b5 = DefaultBindings();
  b5.keys[(unsigned)CustomReaderAction::ZOOM_IN] = PhysKey::KEY_L;
  ReaderControls s5 = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(s5, b5, key);
  test::ExpectEqU("ZOOM_IN → zoom_in", s5.zoom_in, key.l);

  // ZOOM_OUT → zoom_out
  CustomBindings b6 = DefaultBindings();
  b6.keys[(unsigned)CustomReaderAction::ZOOM_OUT] = PhysKey::KEY_R;
  ReaderControls s6 = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(s6, b6, key);
  test::ExpectEqU("ZOOM_OUT → zoom_out", s6.zoom_out, key.r);

  // READING_MODE → reading_mode (NOT color_cycle)
  CustomBindings b7 = DefaultBindings();
  b7.keys[(unsigned)CustomReaderAction::READING_MODE] = PhysKey::KEY_SELECT;
  ReaderControls s7 = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(s7, b7, key);
  test::ExpectEqU("READING_MODE → reading_mode", s7.reading_mode, key.select);
  test::ExpectEqU("color_cycle NOT changed by READING_MODE",
                  s7.color_cycle, BuildSchemeDefaults(key, false).color_cycle);

  // READER_MENU → open_settings
  CustomBindings b8 = DefaultBindings();
  b8.keys[(unsigned)CustomReaderAction::READER_MENU] = PhysKey::KEY_START;
  ReaderControls s8 = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(s8, b8, key);
  test::ExpectEqU("READER_MENU → open_settings", s8.open_settings, key.start);

  // CHAPTER_NEXT → fixed_chapter_next
  CustomBindings b9 = DefaultBindings();
  b9.keys[(unsigned)CustomReaderAction::CHAPTER_NEXT] = PhysKey::KEY_ZL;
  ReaderControls s9 = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(s9, b9, key);
  test::ExpectEqU("CHAPTER_NEXT → fixed_chapter_next",
                  s9.fixed_chapter_next, key.zl);

  // CHAPTER_PREV → fixed_chapter_prev
  CustomBindings b10 = DefaultBindings();
  b10.keys[(unsigned)CustomReaderAction::CHAPTER_PREV] = PhysKey::KEY_ZR;
  ReaderControls s10 = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(s10, b10, key);
  test::ExpectEqU("CHAPTER_PREV → fixed_chapter_prev",
                  s10.fixed_chapter_prev, key.zr);

  // EXIT_READER → back_to_library
  CustomBindings b11 = DefaultBindings();
  b11.keys[(unsigned)CustomReaderAction::EXIT_READER] = PhysKey::KEY_B;
  ReaderControls s11 = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(s11, b11, key);
  test::ExpectEqU("EXIT_READER → back_to_library",
                  s11.back_to_library, key.b);
}


// ============================================================
// 15. Labels, masks and PAGE_PREV in fixed layout
// ============================================================
static void TestLabelsAndMasks() {
  for (unsigned i = 0; i < (unsigned)CustomReaderAction::COUNT; ++i) {
    CustomReaderAction a = (CustomReaderAction)i;
    test::ExpectTrue("Spanish action label non-empty",
                     ActionLabel(a, false) && ActionLabel(a, false)[0] != 0);
    test::ExpectTrue("English action label non-empty",
                     ActionLabel(a, true) && ActionLabel(a, true)[0] != 0);
  }
  test::ExpectTrue("key label A",
                   PhysKeyName(PhysKey::KEY_A, false)[0] == 'A');
  test::ExpectTrue("key label C-Stick non-empty",
                   PhysKeyName(PhysKey::KEY_CSTICK_UP, true)[0] != 0);

  TestKeyMap key;
  test::ExpectEqU("PhysKeyFromMask single key",
                  (unsigned)PhysKeyFromMask(key.l, key),
                  (unsigned)PhysKey::KEY_L);
  test::ExpectEqU("PhysKeyFromMask rejects two keys",
                  (unsigned)PhysKeyFromMask(key.a | key.b, key),
                  (unsigned)PhysKey::KEY_NONE);
  test::ExpectEqU("PhysKeyFromMask rejects zero",
                  (unsigned)PhysKeyFromMask(0, key),
                  (unsigned)PhysKey::KEY_NONE);

  CustomBindings b = DefaultBindings();
  b.keys[(unsigned)CustomReaderAction::PAGE_PREV] = PhysKey::KEY_ZR;
  ReaderControls s = BuildSchemeDefaults(key, false);
  ApplyCustomBindings(s, b, key);
  test::ExpectEqU("PAGE_PREV fixed_page_prev synced",
                  s.fixed_page_prev, key.zr);
  test::ExpectEqU("PAGE_PREV repeat_prev_dpad set",
                  s.page_repeat_prev_dpad, key.zr);
  test::ExpectEqU("PAGE_PREV repeat_prev_circle cleared",
                  s.page_repeat_prev_circle, 0u);
}

int main() {
  TestDefaultControls();
  TestIndividualAssignment();
  TestConflictWithSchemeDefault();
  TestConflictBetweenCustomControls();
  TestSwapAssignments();
  TestCancellation();
  TestButtonBAssignment();
  TestRestoration();
  TestPersistence();
  TestCorruptConfig();
  TestRepetitionNoDouble();
  TestHardwareAvailability();
  TestSafeExit();
  TestActionFunctionCorrespondence();
  TestLabelsAndMasks();

  printf("All custom binding tests passed.\n");
  return 0;
}
