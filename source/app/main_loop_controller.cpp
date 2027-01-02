#include "shared/sd_space_monitor.h"
#include "ui/notice_queue.h"
#include "shared/fixed_layout_perf.h"
#include "shared/frame_stats.h"
#include "manga_audit19.h"
/*
    3dslibris - main_loop_controller.cpp
    Adapted from dslibris for Nintendo 3DS.

    Original attribution (dslibris): Ray Haleblian, GPLv2+.
    Modified for Nintendo 3DS by Rigle.

    Summary:
    - Main loop controller for the 3DS port, driving the per-frame app update cycle.
    - Dispatches behavior by AppMode, including browser, reader, opening, prefs, and menus.
    - Handles applet suspend/resume flow, pending boot reopen, and browser warmup/background jobs.
    - Presents updated frames only when the UI has dirty content.
*/

#include "app/main_loop_controller.h"
#include "manga_online.h"

#include <3ds.h>
#include <string>

#include "app/app.h"
#include "app/screen_idle_controller.h"
#include "book/book.h"
#include "shared/boot_trace.h"
#include "shared/debug_log.h"
#include "library/browser_warmup_utils.h"
#include "shared/debug_runtime_mode.h"
#include "shared/mcp_input_mailbox.h"
#include "shared/perf_turn.h"
#ifdef DSLIBRIS_DEBUG
#include <malloc.h>
#include <string.h>
#endif
#include "settings/prefs.h"
#include "manga_reader_options.h"
#include "shared/browser_exit_policy.h"
#include "manga_motion.h"
#ifdef __3DS__
#include "manga_audit19.h"
#include "formats/common/fixed_layout_gpu_renderer.h"
#endif

MainLoopController::MainLoopController(App &app) : app_(app) {}


#ifdef DSLIBRIS_PERF_TURN
namespace {
unsigned long long PerfUs(u64 ticks) {
  return ticks * 1000000ull / SYSCLOCK_ARM11;
}

// One unbuffered line per frame that drew or presented a book page.
void EmitPerfTurn(App &app, AppMode mode, u64 vblank_ticks, u64 frame_ticks) {
  perf_turn::Counters &c = perf_turn::C();
  static unsigned s_lines = 0;
  if (!(c.draws || (mode == AppMode::Book && c.t[perf_turn::kSwap])))
    return;
  Book *book = app.GetCurrentBook();
  char heap[48] = "";
  if ((s_lines++ % 25u) == 0u)
    snprintf(heap, sizeof(heap), " heap_used=%d heap_free=%d",
             (int)mallinfo().uordblks, (int)osGetMemRegionFree(MEMREGION_ALL));
  DBG_LOGF(&app,
           "PERF_TURN t=%llu pos=%d vb=%llu frame=%llu handle=%llu pump=%llu setpos=%llu "
           "draw=%llu begin=%llu tokens=%llu hl=%llu trim=%llu gmiss=%llu "
           "status=%llu blit=%llu flush=%llu swap=%llu draws=%u hit=%u miss=%u "
           "cvb=%llu cpb=%llu cvt=%llu cpt=%llu ft=%u readB=%llu resB=%llu%s",
           (unsigned long long)osGetTime(), book ? book->GetPosition() : -1,
           PerfUs(vblank_ticks),
           PerfUs(frame_ticks), PerfUs(c.t[perf_turn::kHandle]),
           PerfUs(c.t[perf_turn::kPump]), PerfUs(c.t[perf_turn::kSetPos]),
           PerfUs(c.t[perf_turn::kDraw]), PerfUs(c.t[perf_turn::kBegin]),
           PerfUs(c.t[perf_turn::kTokens]), PerfUs(c.t[perf_turn::kHighNum]),
           PerfUs(c.t[perf_turn::kTrim]), PerfUs(c.t[perf_turn::kGlyphMiss]),
           PerfUs(c.t[perf_turn::kStatus]), PerfUs(c.t[perf_turn::kBlit]),
           PerfUs(c.t[perf_turn::kFlush]), PerfUs(c.t[perf_turn::kSwap]),
           c.draws, c.glyph_hit, c.glyph_miss,
           PerfUs(c.t[perf_turn::kBlitConvBot]), PerfUs(c.t[perf_turn::kBlitCopyBot]),
           PerfUs(c.t[perf_turn::kBlitConvTop]), PerfUs(c.t[perf_turn::kBlitCopyTop]),
           c.ft_loads, c.read_bytes,
           c.resident_bytes, heap);
}
} // namespace
#endif

#ifdef __3DS__
extern void MangaStop15();
extern "C" void MangaDrainPersist15(int) __attribute__((weak));
#endif
int MainLoopController::RunMainLoop()
{
#ifdef __3DS__
  struct Stop15 { ~Stop15(){ MangaStop15(); } } stop15;
#endif
#ifdef DSLIBRIS_DEBUG
  DBG_LOGF(&app_, "PERF schema=1 new3ds=%d homebrew=%d units=us pages=1-based memory=bytes",
           app_.IsNew3dsDevice() ? 1 : 0, app_.IsHomebrewEnvironment() ? 1 : 0);
  AppMode last_mode = app_.GetMode();
  int mode_log_budget = 64;
  int heap_log_countdown = 0;
  int lifecycle_log_budget = 32;
#endif
  // Distinguish a paused frame from an exit. A false boolean used to mean
  // both "continue drawing" and "quit", allowing GSP/HID/cache work after
  // the close signal at one of the frame checkpoints.
  enum class LifecycleFrame { Run, Pause, Quit };
  auto quit_requested = [&]() -> bool {
    if (app_.IsAppletExitRequested() || aptShouldClose())
    {
      boot_trace::Boot("main loop exit requested");
      app_.SetMode(AppMode::Quit);
    }
    return app_.GetMode() == AppMode::Quit;
  };
  auto handle_lifecycle_pause = [&]() -> LifecycleFrame {
    boot_trace::FlushAptHooks();
    if (quit_requested())
      return LifecycleFrame::Quit;
    if (app_.IsAppletSuspended() || !aptIsActive())
    {
      boot_trace::Boot("main loop suspend begin");
#ifdef DSLIBRIS_DEBUG
      if (lifecycle_log_budget > 0)
      {
        DBG_LOGF(&app_, "MAIN lifecycle pause before frame mode=%d",
                 (int)app_.GetMode());
        lifecycle_log_budget--;
      }
#endif
#ifdef __3DS__
      if (MangaDrainPersist15) MangaDrainPersist15(0);
#endif
      app_.HandleAppletSuspend();
      boot_trace::Boot("main loop suspend handled");
      svcSleepThread(1000000LL); // 1ms yield: aptMainLoop() may return briefly while HOME transitions
      return LifecycleFrame::Pause;
    }
    app_.HandleAppletResume();
    boot_trace::FlushAptHooks();
    return quit_requested() ? LifecycleFrame::Quit : LifecycleFrame::Run;
  };

  // The reader can enter suspension from inside a decode, input handler
  // or chapter transition. Recheck before any follow-on work, without
  // paying for the full resume handler during ordinary active frames.
  auto post_work_lifecycle = [&]() -> LifecycleFrame {
    if (quit_requested()) return LifecycleFrame::Quit;
    if (app_.IsAppletSuspended() || !aptIsActive())
      return handle_lifecycle_pause();
    return LifecycleFrame::Run;
  };

  // Restore dimmed or switched-off screens on this thread before
  // aptMainLoop jumps to HOME. Doing it from the APT hook hung the app.
  auto run_apt_main_loop = []() {
    if (aptShouldJumpToHome())
      if (screen_idle::Controller *idle = screen_idle::Instance())
        idle->Restore();
    return aptMainLoop();
  };

  while (run_apt_main_loop())
  {
    if (app_.GetMode() != AppMode::Book)
      fixed_perf::ResetView();
    if (app_.GetMode() == AppMode::Quit)
    {
      // main() calls PrepareForShutdown, which owns the final save.
      return 0;
    }

    // Main loop runs until aptMainLoop returns false (app exit). Handle APT
    // suspend before touching GSP/HID so HOME transitions do not run another
    // frame of graphics/input work after the hook requests suspension.
    {
      const auto lifecycle = handle_lifecycle_pause();
      if (lifecycle == LifecycleFrame::Quit) return 0;
      if (lifecycle == LifecycleFrame::Pause) continue;
    }

#ifdef DSLIBRIS_DEBUG
    if (lifecycle_log_budget > 0)
    {
      DBG_LOGF(&app_, "MAIN before vblank mode=%d", (int)app_.GetMode());
      lifecycle_log_budget--;
    }
#endif
#ifdef DSLIBRIS_PERF_TURN
    const u64 perf_vb_begin = perf_turn::Now();
#endif
    // R09-FINAL: lightweight frame interval window (FPS, median, P95, max,
    // over 50 ms). Fixed histogram; logs once per 300 frames only when
    // logging is enabled, on the main thread, never in a render worker.
    if (audit19::logging23()) {
      static uint64_t last_frame_ms = 0;
      static frame_stats::Window frame_window;
      const uint64_t frame_now_ms = osGetTime();
      if (last_frame_ms && frame_now_ms >= last_frame_ms) {
        const uint64_t dt = frame_now_ms - last_frame_ms;
        if (dt > 1000) {
          frame_window.Reset();
        } else {
          frame_window.Add((uint32_t)dt);
          if (frame_window.frames >= 300) {
            const auto &reader_options = manga_reader::options();
            const int reading_mode = reader_options.book_view
                ? 2
                : (reader_options.dual_screen
                       ? 3
                       : (orientation_utils::IsLandscape(
                              app_.render_orientation)
                              ? 1 : 0));
            audit19::readerLog(
                "r09_frame", -1,
                "fps_x10=%u n=%u median_ms=%u p95_ms=%u max_ms=%u over33=%u "
                "over50=%u mode=%d reading_mode=%d",
                frame_window.FpsX10(), frame_window.frames,
                frame_window.MedianMs(), frame_window.P95Ms(),
                frame_window.max_ms, frame_window.over33, frame_window.over50,
                (int)app_.GetMode(), reading_mode);
            frame_window.Reset();
          }
        }
      }
      last_frame_ms = frame_now_ms;
    }
    gspWaitForVBlank(); // Sync with display refresh to avoid tearing and control frame timing.
#ifdef DSLIBRIS_PERF_TURN
    const u64 perf_frame_begin = perf_turn::Now();
    const u64 perf_vb_ticks = perf_frame_begin - perf_vb_begin;
    memset(&perf_turn::C(), 0, sizeof(perf_turn::Counters));
#endif
#ifdef DSLIBRIS_DEBUG
    if (lifecycle_log_budget > 0)
    {
      DBG_LOGF(&app_, "MAIN after vblank mode=%d suspended=%u",
               (int)app_.GetMode(), app_.IsAppletSuspended() ? 1u : 0u);
      lifecycle_log_budget--;
    }
#endif
    {
      const auto lifecycle = handle_lifecycle_pause();
      if (lifecycle == LifecycleFrame::Quit) return 0;
      if (lifecycle == LifecycleFrame::Pause) continue;
    }

#ifdef DSLIBRIS_DEBUG
    if (lifecycle_log_budget > 0)
    {
      DBG_LOGF(&app_, "MAIN before hid mode=%d", (int)app_.GetMode());
      lifecycle_log_budget--;
    }
#endif
    hidScanInput(); // Update input state for this frame, must be called before reading keys.
    touchPosition raw_touch = {};
    hidTouchRead(&raw_touch);
    u32 frame_keys_down = hidKeysDown();
    u32 frame_keys_held = hidKeysHeld();
#ifdef DSLIBRIS_DEBUG
    mcp_input::SetUserValue(0, (u32)app_.GetMode());
    mcp_input::Apply(frame_keys_down, frame_keys_held, raw_touch);
#endif
    const FrameInput raw_input(frame_keys_down, frame_keys_held,
                               (frame_keys_held & KEY_TOUCH) != 0,
                               (int)raw_touch.px, (int)raw_touch.py,
                               osGetTime());
    screen_idle::Controller *idle = screen_idle::Instance();
    const FrameInput input = idle ? idle->Filter(raw_input) : raw_input;
#ifdef DSLIBRIS_DEBUG
    if (lifecycle_log_budget > 0)
    {
      DBG_LOGF(&app_, "MAIN after hid mode=%d suspended=%u",
               (int)app_.GetMode(), app_.IsAppletSuspended() ? 1u : 0u);
      lifecycle_log_budget--;
    }
#endif
    {
      const auto lifecycle = handle_lifecycle_pause();
      if (lifecycle == LifecycleFrame::Quit) return 0;
      if (lifecycle == LifecycleFrame::Pause) continue;
    }

    // A pending notice (SD card, release notes) holds the boot reopen until it is closed.
    if (app_.HasPendingBootReopen() && !notice_queue::HasPending())
    {
      boot_trace::Boot("main pending boot reopen begin");
      app_.SetPendingBootReopen(false);
      app_.OpenBook();
      boot_trace::Boot("main pending boot reopen done");
    }

#ifdef DSLIBRIS_DEBUG
    if (mode_log_budget > 0 && app_.GetMode() != last_mode)
    {
      app_.PrintStatus("MAIN mode transition");
      app_.PrintStatus(std::string("MAIN mode now=") +
                       std::to_string((int)app_.GetMode()));
      last_mode = app_.GetMode();
      mode_log_budget -= 2;
    }
#endif
    // Dispatch frame processing based on the current app mode, handling input and updates for each mode. After processing, present the frame if it was marked dirty.
    const AppMode input_mode = app_.GetMode();
#ifdef DSLIBRIS_DEBUG
    const uint64_t input_started_ms = osGetTime();
    uint64_t browser_input_ms = 0;
    uint64_t browser_warmup_ms = 0;
#endif
    bool perf_pumped;
    {
      PERF_TURN_SCOPE(kPump);
      perf_pumped = app_.PumpReaderPageCache(input);
    }
    {
      const auto lifecycle = post_work_lifecycle();
      if (lifecycle == LifecycleFrame::Quit) return 0;
      if (lifecycle == LifecycleFrame::Pause) continue;
    }
    if(perf_pumped) {
      app_.PresentIfDirty();
#ifdef DSLIBRIS_PERF_TURN
      EmitPerfTurn(app_, input_mode, perf_vb_ticks, perf_turn::Now() - perf_frame_begin);
#endif
      continue;
    }
    switch (app_.GetMode())
    {
    case AppMode::Book:
      {
        PERF_TURN_SCOPE(kHandle);
        app_.HandleEventInBook(input);
        {
          const auto lifecycle = post_work_lifecycle();
          if (lifecycle == LifecycleFrame::Quit) return 0;
          if (lifecycle == LifecycleFrame::Pause) continue;
        }
#ifdef __3DS__
        extern int MangaTick15();
        if(app_.GetMode()==AppMode::Book){
          int transition=MangaTick15();
          if (quit_requested()) return 0;
          if(transition>0){
            // The chapter transaction owns rollback if suspension was
            // signalled during MangaTick15 after its target was prepared.
            bool switched=app_.TransitionChapter15();
            const auto lifecycle = post_work_lifecycle();
            if (lifecycle == LifecycleFrame::Quit) return 0;
            if (lifecycle == LifecycleFrame::Pause) continue;
            if(!switched && app_.GetCurrentBook())
              app_.GetCurrentBook()->DrawCurrentCbzView(app_.ts.get());
          }else{
            const auto lifecycle = post_work_lifecycle();
            if (lifecycle == LifecycleFrame::Quit) return 0;
            if (lifecycle == LifecycleFrame::Pause) continue;
            if (transition<0 && app_.GetCurrentBook())
              app_.GetCurrentBook()->DrawCurrentCbzView(app_.ts.get());
          }
        }
#endif
      }
      {
        const auto lifecycle = post_work_lifecycle();
        if (lifecycle == LifecycleFrame::Quit) return 0;
        if (lifecycle == LifecycleFrame::Pause) continue;
      }
      // Present the page and its HUD together. Painting the HUD first marks
      // the retained preview dirty before each pan and then gets erased by it.
      {
        PERF_TURN_SCOPE(kStatus);
        app_.UpdateStatus();
      }
      break;

    case AppMode::Opening:
      app_.UpdateStatus();
      app_.HandleEventInOpening(input);
      break;

    case AppMode::Browser: {
      extern std::string MangaMenu();
      auto &opt = manga_reader::options();
      if(opt.workScoped){const int saved=opt.savedMode;opt.workScoped=false;app_.ApplyReadingMode((reading_mode_utils::Mode)saved);}
      opt.workZoom=-1;opt.workDirection=-1;
      opt.orientation = orientation_utils::IsLandscape(app_.reader_layout.orientation)
          ? orientation_utils::ORIENT_LANDSCAPE : orientation_utils::ORIENT_TURNED_LEFT;
      opt.capable = app_.ts->IsWideTopScreenCapable();
      opt.model = app_.ts->MangaModel();
      opt.resolve();
      const std::string target = MangaMenu();
      opt.finishReturn();
      if (quit_requested()) return 0;
      if (opt.orientation != app_.reader_layout.orientation ||
          opt.wide != app_.prefs->fixed_layout_wide_top_screen) {
        app_.SetOrientation(opt.orientation);
        app_.prefs->fixed_layout_wide_top_screen = opt.wide;
        app_.prefs->RequestWrite();
        app_.prefs->FlushPendingWrite(true);
      }
      // R09C-BOOKVIEW: Manga3DS Settings requested the existing custom
      // controls submenu. Return to Browser (Manga3DS Ajustes tab) afterward
      // instead of treating this empty menu result as an exit request.
      if (opt.request_controls) {
        opt.request_controls = false;
        app_.ShowControlsView(AppMode::Browser);
        break;
      }
      if (target.empty()) {
        extern bool MangaShouldQuit();
        if(browser_exit_policy::ShouldExit(true,MangaShouldQuit(),app_.IsAppletExitRequested()||aptShouldClose()))return 0;
        // A recoverable menu or setup error must not exit to the console HOME.
        continue;
      }
      int openResult = -1;
      if(manga_online::IsVirtual(target)) {
        Book *b=app_.AddOnlineBook(manga_online::Folder(),target.substr(14));
        if(b){app_.SetSelectedBook(b);openResult=app_.OpenBook();}
      } else {
      app_.StartupFindBooks();
      for (Book *b : app_.books) {
        if (b && target == b->GetFileName()) {
          app_.SetSelectedBook(b);
          openResult = app_.OpenBook();
          break;
        }
      }
      }
      extern void MangaOpenResult(int, const std::string &);
      MangaOpenResult(openResult, target);
      continue;
    }

    case AppMode::Quit:
      // main() calls PrepareForShutdown, which owns the final save.
      return 0;

    case AppMode::Prefs:
      app_.PrefsHandleEvent(input);
      if (app_.GetMode() != AppMode::Prefs)
        break;
      if (app_.IsPrefsDirty())
        app_.PrefsDraw();
      break;

    case AppMode::PrefsControls:
      if (app_.PrefsControlsHandleEvent(input)) {
        if (app_.GetMode() == AppMode::PrefsControls)
          app_.CloseControlsView();
        app_.MarkPrefsDirty();
        break;
      }
      if (app_.IsPrefsDirty())
        app_.PrefsControlsDraw();
      break;

    case AppMode::PrefsFont:
    case AppMode::PrefsFontBold:
    case AppMode::PrefsFontItalic:
    case AppMode::PrefsFontBoldItalic:
      app_.RunFontMenuFrame(input);
      break;

    case AppMode::Bookmarks:
      app_.RunBookmarksMenuFrame(input);
      break;

    case AppMode::Chapters:
      app_.RunChaptersMenuFrame(input);
      break;

    case AppMode::ImageViewer:
      app_.RunImageViewerFrame(input);
      break;

    case AppMode::Search:
      app_.RunSearchFrame(input);
      break;

    case AppMode::LibraryPreload:
      app_.RunLibraryPreloadFrame(input);
      break;

    case AppMode::LibrarySearch:
      app_.RunLibrarySearchFrame(input);
      break;

    case AppMode::BookInfo:
      app_.RunBookInfoFrame(input);
      break;

    case AppMode::Stats:
      app_.RunStatsFrame(input);
      break;
    }

    {
      const auto lifecycle = post_work_lifecycle();
      if (lifecycle == LifecycleFrame::Quit) return 0;
      if (lifecycle == LifecycleFrame::Pause) continue;
    }

    app_.TickReadingStats(input);
    {
      const auto lifecycle = post_work_lifecycle();
      if (lifecycle == LifecycleFrame::Quit) return 0;
      if (lifecycle == LifecycleFrame::Pause) continue;
    }

    if (app_.GetMode() == AppMode::Browser) continue;
    if (app_.GetMode() == AppMode::Browser && app_.IsBrowserDirty())
      app_.browser_draw();

    if (app_.GetMode() == AppMode::Browser &&
        app_.ShouldSkipNextBrowserPresent() && !app_.IsBrowserDirty() &&
        !app_.ts->HasDirtyScreens())
    {
      app_.ClearSkipNextBrowserPresent();
    }
    else
    {
#ifdef __3DS__
      auto &quality=manga_reader::options();
      const auto before05=quality.panStart?osGetTime():0;
#endif
      app_.PresentIfDirty();
      {
        const auto lifecycle = post_work_lifecycle();
        if (lifecycle == LifecycleFrame::Quit) return 0;
        if (lifecycle == LifecycleFrame::Pause) continue;
      }
#ifdef __3DS__
      if(quality.streamQueued && !app_.IsAppletSuspended() && aptIsActive() &&
         (fixed_layout_gpu::WillDraw(app_.ts.get()) ||
          fixed_layout_gpu::PresentationFailed(app_.ts.get())) &&
         app_.GetMode()==AppMode::Book && app_.GetCurrentBook()){
        quality.gpuFault=true;quality.panGpu=false;
        fixed_layout_gpu::Software(app_.ts.get(),true);
        {
          const auto lifecycle = post_work_lifecycle();
          if (lifecycle == LifecycleFrame::Quit) return 0;
          if (lifecycle == LifecycleFrame::Pause) continue;
        }
        app_.GetCurrentBook()->DrawCurrentCbzView(app_.ts.get());
        {
          const auto lifecycle = post_work_lifecycle();
          if (lifecycle == LifecycleFrame::Quit) return 0;
          if (lifecycle == LifecycleFrame::Pause) continue;
        }
        app_.PresentIfDirty();
        {
          const auto lifecycle = post_work_lifecycle();
          if (lifecycle == LifecycleFrame::Quit) return 0;
          if (lifecycle == LifecycleFrame::Pause) continue;
        }
        audit19::readerLog("r05_fallback",-1,"frame_failed=1");
      }
      quality.streamQueued=false;
      if(quality.panStart){
        const auto now=osGetTime();
        manga_reader::motion(quality.panGpu).record(quality.panStart,before05,now,quality.lastPan);
        quality.lastPan=now;quality.panStart=0;
      }else quality.lastPan=0;
#endif
    }
#ifdef DSLIBRIS_PERF_TURN
    EmitPerfTurn(app_, input_mode, perf_vb_ticks, perf_turn::Now() - perf_frame_begin);
    const uint64_t input_elapsed_ms = osGetTime() - input_started_ms;
    if (input_elapsed_ms >= 32 && input_mode == AppMode::Browser)
      DBG_LOGF(&app_, "TIMING: ui_frame mode=%d ms=%llu keys=%lu held=%lu browser_input_ms=%llu browser_warmup_ms=%llu browser_draw_present_ms=%llu",
               (int)input_mode, (unsigned long long)input_elapsed_ms,
               (unsigned long)input.keys_down, (unsigned long)input.keys_held,
               (unsigned long long)browser_input_ms,
               (unsigned long long)browser_warmup_ms,
               (unsigned long long)(input_elapsed_ms - browser_input_ms - browser_warmup_ms));
    else if (input_elapsed_ms >= 32)
      DBG_LOGF(&app_, "TIMING: ui_frame mode=%d ms=%llu keys=%lu held=%lu",
               (int)input_mode, (unsigned long long)input_elapsed_ms,
               (unsigned long)input.keys_down, (unsigned long)input.keys_held);
#endif

    // Present the input response before SD writes or non-preemptible jobs.
    {
      const auto lifecycle = post_work_lifecycle();
      if (lifecycle == LifecycleFrame::Quit) return 0;
      if (lifecycle == LifecycleFrame::Pause) continue;
    }
    const bool leaving_prefs =
        (input_mode == AppMode::Prefs || input_mode == AppMode::PrefsControls) &&
        app_.GetMode() != AppMode::Prefs && app_.GetMode() != AppMode::PrefsControls;
    bool wrote_prefs = false;
    if (!app_.IsAppletSuspended() && aptIsActive() &&
        !manga_reader::options().postpone(osGetTime()) &&
        (leaving_prefs || (input.keys_down == 0 && input.keys_held == 0))) {
      wrote_prefs = app_.prefs->FlushPendingWrite(leaving_prefs);
      const auto lifecycle = post_work_lifecycle();
      if (lifecycle == LifecycleFrame::Quit) return 0;
      if (lifecycle == LifecycleFrame::Pause) continue;
    }
    if (!wrote_prefs && !app_.IsAppletSuspended() && aptIsActive() &&
        input.keys_down == 0 && input.keys_held == 0 &&
        !manga_reader::options().postpone(osGetTime())) {
      app_.FlushReadingStats(false);
      const auto lifecycle = post_work_lifecycle();
      if (lifecycle == LifecycleFrame::Quit) return 0;
      if (lifecycle == LifecycleFrame::Pause) continue;
    }
    if (!wrote_prefs && app_.GetMode() == AppMode::Browser &&
        input.keys_down == 0 && input.keys_held == 0 &&
        !debug_runtime::BrowserWarmupDisabled() &&
        !app_.IsAppletSuspended() && aptIsActive() &&
        browser_warmup_utils::IsBrowserWarmupIdle(
            osGetTime(), app_.GetBrowserLastInteractionMs(),
            app_.IsBrowserWaitingInputRelease())) {
      app_.ProcessJobs(3);
      const auto lifecycle = post_work_lifecycle();
      if (lifecycle == LifecycleFrame::Quit) return 0;
      if (lifecycle == LifecycleFrame::Pause) continue;
    }
    // Idle-only glyph prewarm; also resets itself outside book mode.
    app_.TickReaderGlyphPrewarm(input);
    fixed_perf::Flush(&app_);
  }
  fixed_perf::Flush(&app_);
  // PrepareForShutdown persists before releasing the current book.
  return 0;
}
