// Manga3DS 0.1.2-R07 online chapter transition.
// Keeps the previous chapter framebuffer visible while the next/previous
// virtual CBZ chapter is parsed, its first page is decoded by the retained
// online worker and the old book is torn down. The book/page swap happens
// only once the incoming first page is ready, preserving orientation, zoom
// and reader mode without drawing a library/menu/splash frame.
#include "app/app.h"

#include <3ds.h>
#include <time.h>
#include <algorithm>
#include <string>

#include "book/book.h"
#include "book/book_parser.h"
#include "formats/cbz/cbz_state.h"
#include "formats/cbz/cbz_worker.h"
#include "formats/common/fixed_layout_screen_constants.h"
#include "manga_audit19.h"
#include "manga_online.h"
#include "manga_progress.h"
#include "manga_reader_options.h"
#include "reader/book_page_nav.h"
#include "shared/path_constants.h"
#include "ui/text.h"

std::string MangaMenuTransition();
void MangaTransitionAbort15(const std::string &oldFile, int page, int count, bool online);
void MangaOpenResult(int result, const std::string &target);

namespace {

bool IncomingPageReady(const Book::CbzState &s, int page) {
  const int zoom = s.viewport.zoom_index;
  auto match = [&](const Book::CbzState::AdjacentSlot &slot) {
    return slot.page == page && CbzPreviewCacheValid(slot.preview, page) &&
           CbzBitmapCacheValid(slot.interactive, page, zoom);
  };
  if (CbzPreviewCacheValid(s.current_preview, page) &&
      CbzBitmapCacheValid(s.current_interactive, page, zoom))
    return true;
  return match(s.next_slot) || match(s.prev_slot) || match(s.second_prev);
}

} // namespace

bool App::TransitionChapter15()
{
  const u64 started = osGetTime();
  Book *old = GetCurrentBook();
  const std::string oldFile = old && old->GetFileName() ? old->GetFileName() : "";
  const bool oldOnline = old && old->GetFolderName() && std::string(old->GetFolderName()) == manga_online::Folder();
  const int oldPage = old ? old->GetPosition() : -1;
  const int oldCount = old ? old->GetPageCount() : 0;

  // The APT hook can run during staging, parsing or VBlank. Do not
  // continue decoding or publish the incoming frame after the app has
  // suspended or begun closing. Keep the outgoing chapter until commit.
  auto inactive = [&]() {
    return ShouldAbortWork() || aptShouldClose() || !aptIsActive();
  };
  if (inactive()) {
    if (!oldFile.empty()) MangaTransitionAbort15(oldFile, oldPage, oldCount, oldOnline);
    return false;
  }

  // MangaMenuTransition performs the same progress bookkeeping as the normal
  // menu path, but does not draw menus and does not drop an adopted transfer.
  const std::string target = MangaMenuTransition();
  if (inactive() || target.empty() || !old || !old->IsCbz()) {
    audit19::eventf("transition_failed", oldPage, "reason=target");
    if (!oldFile.empty()) MangaTransitionAbort15(oldFile, oldPage, oldCount, oldOnline);
    return false;
  }

  const int dir = m3::passage15().entry;
  const bool reverse = dir < 0;
  const bool virtualTarget = manga_online::IsVirtual(target);
  const std::string file = virtualTarget ? target.substr(14) : target;
  const std::string folder = virtualTarget ? std::string(manga_online::Folder())
                                           : paths::GetBookDir();
  Book::CbzState *oldState = old->GetCbzState();
  const int oldW = oldState ? oldState->target_top_width : 0;
  const int oldH = oldState ? oldState->target_top_height : 0;
  audit19::eventf("transition_start", oldPage,
                  "dir=%d file_id=%08x old_width=%d old_height=%d mode=%d orientation=%d virtual=%d",
                  dir, audit19::urlId(oldFile), oldW, oldH, (int)GetMode(),
                  (int)reader_layout.orientation, virtualTarget ? 1 : 0);
  audit19::eventf("transition_keep_frame", oldPage,
                  "file_id=%08x preserved=1 target_id=%08x",
                  audit19::urlId(oldFile), audit19::urlId(target));

  const u64 prepareStart = osGetTime();
  Book *next = AddOnlineBook(folder, file);
  if (!next || next == old) {
    audit19::eventf("transition_failed", oldPage, "reason=book_alloc");
    MangaTransitionAbort15(oldFile, oldPage, oldCount, oldOnline);
    return false;
  }
  auto rollback = [&]() {
    next->SuspendFixedLayoutWorkers();
    next->Close();
    MangaTransitionAbort15(oldFile, oldPage, oldCount, oldOnline);
    return false;
  };
  if (inactive()) return rollback();
  if (next->GetPageCount() > 0)
    next->Close();
  if (inactive()) return rollback();

  const unsigned int sessionId = AllocateBookSessionId();
  next->SetOpenSessionId(sessionId);
  const u8 openErr = book_parser::Open(next);
  Book::CbzState *state = next->GetCbzState();
  if (inactive()) return rollback();
  if (openErr != 0 || !state || state->page_count == 0) {
    audit19::eventf("transition_failed", oldPage,
                    "reason=parse err=%d", (int)openErr);
    next->Close();
    MangaTransitionAbort15(oldFile, oldPage, oldCount, oldOnline);
    return false;
  }

  // Restore an explicit saved page when one exists; for a chapter entry
  // (next -> first page, previous -> last page) Progress12::restore applies
  // passage15().entry. Otherwise fall back to the same endpoints.
  m3::requested12().restore(next);
  int page = next->GetPosition();
  if (page < 0 || page >= (int)state->page_count)
    page = reverse ? (int)state->page_count - 1 : 0;
  next->SetPosition(page);

  // Preconfigure the same target geometry and zoom as the outgoing chapter so
  // the worker decodes the real presentation size and the draw does not reset
  // the viewport on its first frame.
  const bool wide = ts && ts->IsWideTopScreenActive();
  const fixed_layout_screen::TargetDimensions top =
      fixed_layout_screen::TargetDims((unsigned char)next->GetOrientation(), true);
  const fixed_layout_screen::TargetDimensions bottom =
      fixed_layout_screen::TargetDims((unsigned char)next->GetOrientation(), false);
  state->wide_top_screen = wide;
  state->target_top_width = top.width;
  state->target_top_height = top.height;
  state->target_bottom_width = bottom.width;
  state->target_bottom_height = bottom.height;
  const int restoreZoom = m3::passage15().restoreZoom;
  if (restoreZoom >= 0)
    state->viewport.zoom_index = std::min(restoreZoom, state->viewport.max_zoom_index);
  state->viewport.center_x = 0.5f;
  state->viewport.center_y = 0.5f;
  state->opening15 = false;

  const u64 parseDone = osGetTime();
  const bool hasWorker = state->worker != nullptr;
  bool canceled = false;
  bool prepared = false;
  if (inactive()) return rollback();
  if (virtualTarget && hasWorker) {
    state->requested = page;
    PumpCbzPreloadWorker(state, page);
    const u64 waitStart = osGetTime();
    for (;;) {
      if (inactive()) { canceled = true; break; }
      PumpCbzPreloadWorker(state, page);
      if (inactive()) { canceled = true; break; }
      if (IncomingPageReady(*state, page)) {
        prepared = true;
        break;
      }
      if (state->failed_page == page)
        break;
      if (osGetTime() - waitStart > 20000) {
        audit19::eventf("transition_failed", page, "reason=preload_timeout");
        break;
      }
      if (inactive() || !aptMainLoop() || inactive()) {
        canceled = true;
        break;
      }
      hidScanInput();
      if (hidKeysDown() & KEY_B) {
        canceled = true;
        audit19::eventf("transition_cancel", page, "reason=user_b");
        break;
      }
      if (inactive()) { canceled = true; break; }
      gspWaitForVBlank();
    }
  } else {
    // No background worker (old 3DS online) or a local downloaded CBZ: load
    // and decode the incoming page into its caches without presenting. The
    // old framebuffer remains on screen until the atomic swap below.
    next->DrawCurrentCbzView(ts.get());
    prepared = CbzPreviewCacheValid(state->current_preview, page) ||
               CbzBitmapCacheValid(state->current_interactive, page,
                                   state->viewport.zoom_index);
    if(state->dual_screen_active && state->current_source.page==page &&
       !state->current_source.bitmap.pixels.empty()) prepared=true;
    if (state->failed_page == page)
      prepared = false;
  }
  const u64 preloadDone = osGetTime();
  if (inactive()) { canceled = true; prepared = false; }
  // A parsed local multi-page chapter with a permanently damaged entry
  // must still be enterable: its error screen offers page navigation. Do
  // not silently skip the damaged page or leave the reader stuck forever in
  // the previous chapter. Network, memory, cancellation and unusable archive
  // failures still roll back; a single damaged page remains a failed open.
  const bool damagedEntry = !prepared && !canceled && !virtualTarget &&
      state->page_count > 1 && state->failed_page == page &&
      state->permanent_failed_page == page;
  if (!prepared && !damagedEntry) {
    if (!canceled)
      audit19::eventf("transition_failed", page, "reason=preload_failed failed=%d",
                      state->failed_page);
    return rollback();
  }
  if (damagedEntry)
    audit19::eventf("transition_damaged_entry", page, "dir=%d pages=%d", dir,
                    (int)state->page_count);
  audit19::eventf("transition_prepare", page,
                  "dir=%d parsed=1 worker=%d virtual=%d parse_ms=%llu preload_ms=%llu pages=%d zoom=%d",
                  dir, hasWorker ? 1 : 0, virtualTarget ? 1 : 0,
                  (unsigned long long)(parseDone - prepareStart),
                  (unsigned long long)(preloadDone - parseDone),
                  (int)state->page_count, state->viewport.zoom_index);

  // Incoming page is resident or has a recoverable local error screen.
  // Close the outgoing chapter and swap
  // atomically; the presentation itself happens in the framing main loop.
  const u64 releaseStart = osGetTime();
  if (inactive()) return rollback();
  CloseBook();
  SetSelectedBook(next);
  SetCurrentBook(next);
  SetCurrentBookSessionId(sessionId);
  next->SetLayoutRevision(GetLayoutRevision());
  next->SetLastOpenedTime((uint32_t)time(NULL));
  const u64 releaseDone = osGetTime();

  // CloseBook has crossed the commit boundary. Keep the selected book
  // and adopted chapter consistent even if suspend/exit arrives during
  // release. Resume will mark the reader dirty; never paint while inactive.
  if (inactive()) {
    MangaOpenResult(0, target);
    return true;
  }
  ShowCurrentBookView();
  const u64 drawStart = osGetTime();
  if (inactive()) {
    MangaOpenResult(0, target);
    return true;
  }
  book_nav::DrawPage(next, ts.get());
  const u64 drawn = osGetTime();
  MangaOpenResult(0, target);
  audit19::readerLog("transition_present", page,
      "dir=%d total_ms=%llu parse_ms=%llu preload_ms=%llu release_ms=%llu draw_ms=%llu orientation=%d zoom=%d mode=%d pages=%d",
      dir, (unsigned long long)(drawn - started),
      (unsigned long long)(parseDone - prepareStart),
      (unsigned long long)(preloadDone - parseDone),
      (unsigned long long)(releaseDone - releaseStart),
      (unsigned long long)(drawn - drawStart),
      (int)next->GetOrientation(), state->viewport.zoom_index,
      (int)GetMode(), (int)state->page_count);
  audit19::eventf("transition_present", page,
                  "dir=%d total_ms=%llu release_ms=%llu draw_ms=%llu orientation=%d zoom=%d mode=%d",
                  dir, (unsigned long long)(drawn - started),
                  (unsigned long long)(releaseDone - releaseStart),
                  (unsigned long long)(drawn - drawStart),
                  (int)next->GetOrientation(), state->viewport.zoom_index,
                  (int)GetMode());
  return true;
}
