#pragma once

#include "ui/button.h"
#include "menus/go_to_page_dialog.h"
#include "reader/reader_custom_bindings.h"

class App;
struct FrameInput;

class SettingsController {
public:
  explicit SettingsController(App &app);

  void ShowSettingsView(bool from_book);
  void ShowControlsView();
  void ToggleCurrentBookMobiLineWrapFix();
  unsigned char PrefsVisibleButtonCount() const;
  void PrefsInit();
  void PrefsDraw();
  void PrefsHandleEvent(const FrameInput &input);
  void PrefsHandlePress();
  void PrefsHandleTouch(const FrameInput &input);
  void PrefsIncreasePixelSize();
  void PrefsDecreasePixelSize();
  void PrefsIncreaseLineSpacing();
  void PrefsDecreaseLineSpacing();
  void PrefsIncreaseParaspacing();
  void PrefsDecreaseParaspacing();
  void PrefsFlipOrientation();
  void PrefsToggleHandedness();
  void PrefsRefreshButton(int index);

  void ControlsDraw();
  bool ControlsHandleEvent(const FrameInput &input);
  int ControlsSelectedIndex() const { return controls_selected_; }
  bool IsControlsRebindPending() const { return controls_rebind_; }
  bool IsControlsConflictActive() const { return controls_conflict_; }
  int ControlsActionCount() const { return (int)reader_custom_bindings::CustomReaderAction::COUNT; }

private:
  App &app_;
  GoToPageDialog go_to_page_dialog_;
  int prefs_general_page_;
  Button button_prefs_page_nav_;
  Button button_prefs_page_next_; // global options page 2 -> 3
  Button button_prefs_library_;  // "library" button shown in book context

  // Custom controls submenu state.
  int controls_selected_;
  int controls_scroll_offset_;
  bool controls_rebind_;
  int controls_rebind_action_;
  bool controls_conflict_;
  reader_custom_bindings::PhysKey controls_conflict_key_;
  int controls_conflict_with_;
  unsigned char controls_return_orientation_; // presentation only; never saved as reader mode

  void ResetToDefaults();
  void ClearAllCaches();
  int EffectiveVisibleCount() const;
  int EffectiveButtonForSlot(int slot) const;
  void GoToPrefsPage(int page, bool select_last = false);

  void ControlsResetDefaults();
  bool ControlsUp();
  bool ControlsDown();
};
