#include "reader/manga_reader_copy.h"
#include "manga_progress.h"
#include "manga_reader_options.h"
#include "manga_audit19.h"
#include "shared/book_view_utils.h"
#include "shared/offline_prefetch_utils.h"
#include "shared/orientation_utils.h"
#include "formats/common/fixed_layout_gpu_upload.h"
#include "shared/fixed_layout_perf.h"
#include "manga_online.h"
#include <utility>
#include "book/book.h"
#include "formats/cbz/cbz_state.h"
#include "formats/cbz/cbz_archive.h"
#include "formats/cbz/cbz_decode.h"
#include "formats/cbz/cbz_worker.h"
#include "formats/djvu/djvu_document.h"
#include "formats/common/format_limits.h"
#include "formats/common/fixed_layout_blit_utils.h"
#include "formats/common/fixed_layout_preview_constants.h"
#include "formats/common/fixed_layout_screen_constants.h"
#include "formats/common/fixed_layout_viewport_utils.h"
#include "formats/common/pdf_view_utils.h"
#include "settings/prefs.h"
#include "shared/debug_runtime_mode.h"
#include "ui/text.h"
#include "shared/debug_log.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <new>

namespace {

static const u32 kCbzInteractiveDeferredDelayMs = 180;
static const u32 kCbzPreloadDeferredDelayMs = 60;

inline bool CbzSourceRenderable(const Book::CbzState::PageBitmap &page_bitmap,
                           int page_index, int zoom_index,
                           int target_width, int target_height) {
  if (page_bitmap.page != page_index || page_bitmap.bitmap.width <= 0 ||
      page_bitmap.bitmap.height <= 0 || (page_bitmap.bitmap.pixels.empty() &&
          !page_bitmap.gpu.Matches(page_bitmap.generation)))
    return false;
  // A successful memory fallback is the best available source for the request.
  // Keep it resident rather than retrying the same decode or duplicating it.
  if (page_bitmap.zoom_index >= zoom_index ||
      page_bitmap.requested_zoom_index >= zoom_index ||
      page_bitmap.retained_zoom_index >= zoom_index)
    return true;
  if (page_bitmap.original_width <= 0 || page_bitmap.original_height <= 0 ||
      target_width <= 0 || target_height <= 0)
    return false;

  // JPEG subsampling can return more pixels than the requested zoom needs.
  // Reuse them only if BOTH dimensions cover the new target; never require
  // more than the original image contains. Keeping the unrounded target is
  // conservative at fractional boundaries (at worst we decode once more).
  const float fit_scale = std::min(
      (float)target_width / page_bitmap.original_width,
      (float)target_height / page_bitmap.original_height);
  const float scale = std::min(1.0f,
      fit_scale * pdf_view_utils::MangaZoomForIndex(zoom_index));
  return page_bitmap.bitmap.width >= page_bitmap.original_width * scale &&
         page_bitmap.bitmap.height >= page_bitmap.original_height * scale;
}

inline bool CbzSourceValid(const Book::CbzState::PageBitmap &page_bitmap,
                           int page_index, int zoom_index,
                           int target_width, int target_height) {
  return !page_bitmap.bitmap.pixels.empty() &&
         CbzSourceRenderable(page_bitmap, page_index, zoom_index,
                             target_width, target_height);
}

inline int ClampCbzPageIndex(int page_index, u16 page_count) {
  if (page_count == 0)
    return 0;
  if (page_index < 0)
    return 0;
  if (page_index >= (int)page_count)
    return (int)page_count - 1;
  return page_index;
}

enum CbzWorkerQueueState {
  CBZ_WORKER_IDLE,
  CBZ_WORKER_PENDING,
  CBZ_WORKER_READY_TO_INTEGRATE
};

struct ScopedTextRenderState {
  explicit ScopedTextRenderState(Text *text)
      : ts(text),
        style(text ? text->GetStyle() : 0),
        color_mode(text ? text->GetColorMode() : 0),
        screen(text ? text->GetScreen() : NULL),
        bottom_margin(text ? text->margin.bottom : 0) {}

  ~ScopedTextRenderState() {
    if (!ts)
      return;
    ts->SetStyle(style);
    ts->SetColorMode(color_mode);
    ts->SetScreen(screen);
    ts->margin.bottom = bottom_margin;
  }

  Text *ts;
  int style;
  int color_mode;
  u16 *screen;
  int bottom_margin;

private:
  ScopedTextRenderState(const ScopedTextRenderState &);
  ScopedTextRenderState &operator=(const ScopedTextRenderState &);
};

CbzWorkerQueueState GetCbzWorkerQueueState(
    const Book::CbzState *cbz_state) {
  if (!cbz_state || !cbz_state->worker)
    return CBZ_WORKER_IDLE;

  const bool job_pending =
      __atomic_load_n(&cbz_state->worker->job_pending, __ATOMIC_ACQUIRE);

  if (job_pending)
    return CBZ_WORKER_PENDING;

  if (cbz_state->worker->job_submitted)
    return CBZ_WORKER_READY_TO_INTEGRATE;

  return CBZ_WORKER_IDLE;
}

void ResetCbzPageBitmap(Book::CbzState::PageBitmap *page_bitmap) {
  if (!page_bitmap)
    return;
  page_bitmap->gpu.Reset();
  ++page_bitmap->generation;
  page_bitmap->page = -1;
  page_bitmap->zoom_index = -1;
  page_bitmap->requested_zoom_index = -1;
  page_bitmap->retained_zoom_index = -1;
  page_bitmap->original_width = 0;
  page_bitmap->original_height = 0;
  page_bitmap->bitmap.width = 0;
  page_bitmap->bitmap.height = 0;
  std::vector<u16>().swap(page_bitmap->bitmap.pixels);
}

bool DecodeCbzPageImageWithFallback(const std::vector<unsigned char> &bytes,
                                    int preferred_zoom_index,
                                    int target_width, int target_height,
                                    CbzDecodedPage *decoded,
                                    int *used_zoom_index,
                                    fz_context **decode_context,
                                    const raster_image::Rgb8Sink *sink = NULL, bool online_page = false,
                                    const unsigned char *raw=nullptr,size_t raw_size=0) {
  if (!decoded)
    return false;
  for (int try_zoom = preferred_zoom_index; try_zoom >= 0; --try_zoom) {
    const bool ok=raw?DecodeCbzPageImageFromMemoryWithContext(raw,raw_size,try_zoom,target_width,target_height,decoded,decode_context,sink,online_page):
                      DecodeCbzPageImageWithContext(bytes, try_zoom, target_width, target_height,
                                      decoded, decode_context, sink, online_page);
    if (ok) {
      if (used_zoom_index)
        *used_zoom_index = try_zoom;
      return true;
    }
    if (!CbzDecodeCanRetryLowerZoom()) break;
  }
  if (used_zoom_index)
    *used_zoom_index = -1;
  return false;
}

void DrawCbzLoadFailure(Book *book, Text *ts, int page_index,
                        const std::string &reason, bool djvu) {
  if (!book || !ts)
    return;

  ScopedTextRenderState saved_state(ts);
  ts->SetStyle(TEXT_STYLE_BROWSER);
  // Temporary night palette; preserve reader settings and DjVu behavior.
  if (!djvu) ts->SetColorMode(1);
  ts->margin.bottom = 0;

  ts->SetScreen(ts->screenleft);
  ts->ClearScreen();
  ts->SetPen(14, 28);
  ts->PrintString(djvu ? "DjVu page unavailable" : m3::readercopy::Current(true,"CBZ page unavailable"));
  ts->SetPen(14, 52);
  char page_msg[48];
  snprintf(page_msg, sizeof(page_msg), m3::readercopy::Current(!djvu,"page %d"), page_index + 1);
  ts->PrintString(page_msg);

  ts->SetScreen(ts->screenright);
  if (!djvu || !book->DrawBottomGradientBackground())
    ts->ClearScreen();
  else
    ts->MarkScreenDirty(ts->screenright);
  ts->SetPen(12, 28);
  ts->PrintString(m3::readercopy::Current(!djvu,"image decode failed"));
  ts->SetPen(12, 48);
  ts->PrintString(djvu ? "use L/R or B to leave" : m3::readercopy::Current(true,"Change page or return to library"));
  if (!reason.empty()) {
    ts->SetPen(12, 72);
    ts->PrintString(m3::readercopy::CurrentError(!djvu,reason.c_str()));
  }
}

pdf_view_utils::NormalizedRect ComputeCurrentCbzViewport(
    const Book::CbzState *cbz_state) {
  float view_w = (float)(cbz_state ? cbz_state->target_top_width
                                   : fixed_layout_screen::kTopScreenWidth);
  float view_h = (float)(cbz_state ? cbz_state->target_top_height
                                   : fixed_layout_screen::kTopScreenHeight);
  if (cbz_state && cbz_state->dual_screen_active) {
    const dual_screen_utils::Geometry g = dual_screen_utils::ComputeGeometry(
        cbz_state->target_top_width, cbz_state->target_top_height,
        cbz_state->target_bottom_width, cbz_state->target_bottom_height);
    view_w = (float)g.virtual_w;
    view_h = (float)g.virtual_h;
  }
  return pdf_view_utils::ComputeViewportRect(
      cbz_state ? cbz_state->page_width : 1.0f,
      cbz_state ? cbz_state->page_height : 1.0f,
      cbz_state ? pdf_view_utils::MangaZoomForIndex(cbz_state->viewport.zoom_index) : 1.0f,
      view_w, view_h,
      cbz_state ? cbz_state->viewport.center_x : 0.5f,
      cbz_state ? cbz_state->viewport.center_y : 0.5f);
}

void RetainCbzPrevious(Book::CbzState *cbz_state,int page_index){
  auto &s=*cbz_state;
  const bool online_worker=s.worker && manga_online::IsVirtual(s.archive_path);
  // R09-OPT-FINAL: offline Book View / Dual Screen also keep recent pages so
  // going back to a recent pair/page is immediate and lossless.
  const bool offline_mode=!s.worker && !s.djvu &&
      !manga_online::IsVirtual(s.archive_path) && s.offline_cache_mode;
  if(!online_worker && !offline_mode)return;
  int old=s.current_interactive.page;
  if(offline_mode){
    if(s.current_source.page>=0 && !s.current_source.bitmap.pixels.empty())
      old=s.current_source.page;
    if(old<0 || old==page_index)return;
    // Move the full-resolution decoded source into the cache shape without a
    // copy, so the retained page keeps the same quality as the live one.
    if(s.current_source.page==old && !s.current_source.bitmap.pixels.empty()){
      ResetCbzBitmapCache(&s.current_interactive);
      s.current_interactive.page=old;
      s.current_interactive.zoom_index=s.viewport.zoom_index;
      s.current_interactive.bitmap_width=s.current_source.bitmap.width;
      s.current_interactive.bitmap_height=s.current_source.bitmap.height;
      s.current_interactive.pixels.swap(s.current_source.bitmap.pixels);
      ResetCbzPageBitmap(&s.current_source);
    }
    if(!CbzBitmapCacheValid(s.current_interactive,old,s.viewport.zoom_index))return;
    // Book View keeps a preview; the Dual Screen sync path may have none.
    if(!CbzPreviewCacheValid(s.current_preview,old) && !s.dual_screen_active)return;
  }else{
    if(old<0 || old==page_index || !s.worker || !manga_online::IsVirtual(s.archive_path) ||
       !CbzPreviewCacheValid(s.current_preview,old) ||
       !CbzBitmapCacheValid(s.current_interactive,old,s.viewport.zoom_index))return;
  }
  auto &history=s.recent14;
  history.remove_if([&](const Book::CbzState::AdjacentSlot &v){return v.page==old;});
  history.emplace_front();
  auto &pair=history.front();
  pair.page=old;pair.zoom_index=s.viewport.zoom_index;
  pair.page_width=s.page_width;pair.page_height=s.page_height;
  std::swap(pair.preview,s.current_preview);
  std::swap(pair.interactive,s.current_interactive);
  s.preview_panel.valid=false;
  // Exclude the incoming pair from eviction. It moves to the screen now.
  // Offline modes keep a smaller history to bound RAM peaks on Old 3DS.
  const size_t history_limit=offline_mode?2u*1024u*1024u:4u*1024u*1024u;
  const unsigned history_max=offline_mode?4u:6u;
  size_t used=0;unsigned retained=0;
  for(auto it=history.begin();it!=history.end();){
    if(it->page==page_index && it->zoom_index==s.viewport.zoom_index){++it;continue;}
    const size_t bytes=(it->preview.pixels.capacity()+it->interactive.pixels.capacity())*sizeof(u16);
    if(retained>=history_max || used+bytes>history_limit)it=history.erase(it);
    else{used+=bytes;++retained;++it;}
  }
}

bool PromoteCbzAdjacentSlotIfMatching(Book::CbzState *cbz_state,
                                      int page_index) {
  if (!cbz_state)
    return false;

  // The idle pump can run before DrawCurrentCbzView. Preserve both paths.
  cbz_state->promote_hit = -1;
  RetainCbzPrevious(cbz_state,page_index);
  Book::CbzState::AdjacentSlot *slot = NULL;
  int slot_kind = -1;
  auto &recent=cbz_state->recent14;
  auto hit=recent.begin();
  while(hit!=recent.end() && (hit->page!=page_index || hit->zoom_index!=cbz_state->viewport.zoom_index))++hit;
  if(hit!=recent.end()){slot=&*hit;slot_kind=0;}
  else if (cbz_state->prev_slot.page == page_index){
    slot = &cbz_state->prev_slot;slot_kind=1;
  } else if (cbz_state->second_prev.page == page_index){
    slot = &cbz_state->second_prev;slot_kind=2;
  } else if (cbz_state->next_slot.page == page_index){
    slot = &cbz_state->next_slot;slot_kind=3;
  }
  auto future_it = cbz_state->future.end();
  if (!slot) {
    for(auto it=cbz_state->future.begin();it!=cbz_state->future.end();++it){
      if(it->page==page_index && it->zoom_index==cbz_state->viewport.zoom_index){
        future_it=it;slot=&*it;slot_kind=4;break;
      }
    }
  }
  if (!slot || slot->zoom_index!=cbz_state->viewport.zoom_index) return false;
  cbz_state->promote_hit = slot_kind;
  if (audit19::logging23())
    audit19::readerLog("r09_cache", page_index, "hit=1 slot=%d zoom=%d",
                       slot_kind, cbz_state->viewport.zoom_index);

  ResetCbzPageBitmap(&cbz_state->current_source);
  ResetCbzBitmapCache(&cbz_state->current_preview);
  ResetCbzBitmapCache(&cbz_state->current_interactive);
  cbz_state->page_width = std::max(1.0f, slot->page_width);
  cbz_state->page_height = std::max(1.0f, slot->page_height);
  std::swap(cbz_state->current_preview, slot->preview);
  std::swap(cbz_state->current_interactive, slot->interactive);
  ResetCbzAdjacentSlot(slot);
  if(hit!=recent.end())recent.erase(hit);
  if (future_it != cbz_state->future.end()) cbz_state->future.erase(future_it);
  cbz_state->preload_pending = false;
  if (cbz_state->requested == page_index) cbz_state->requested = -1;
  return true;
}

static bool CbzForegroundCancelled(){
#ifdef __3DS__
  if(!aptMainLoop())return true;
  hidScanInput();return (hidKeysDown()&KEY_B)!=0;
#else
  return false;
#endif
}

bool EnsureCbzSourceLoaded(Book::CbzState *cbz_state, int page_index,
                           int zoom_index, Text *gpu_text = NULL) {
  if (!cbz_state || page_index < 0 || page_index >= (int)cbz_state->entries.size())
    return false;
  const int sample_floor =
      manga_reader::options().floorIndex(cbz_state->wide_top_screen);
  int decode_target_w = 0, decode_target_h = 0;
  CbzDecodeTarget(*cbz_state, std::max(zoom_index, sample_floor),
                  &decode_target_w, &decode_target_h);
  if (CbzSourceValid(cbz_state->current_source, page_index, zoom_index,
                     decode_target_w, decode_target_h)) {
    if (cbz_state->failed_page == page_index) {
      cbz_state->failed_page = -1;
      cbz_state->permanent_failed_page = -1;
      cbz_state->logged_failed_page = -1;
      cbz_state->last_error.clear();
    }
    if (zoom_index > cbz_state->current_source.zoom_index) {
      const CbzBitmap &bitmap = cbz_state->current_source.bitmap;
      fixed_perf::Record(&cbz_state->entries, page_index, zoom_index,
                         "cbz.reuse_source", 0, 1,
                         bitmap.pixels.size() * sizeof(u16),
                         bitmap.width, bitmap.height);
    }
    return true;
  }
  if (cbz_state->failed_page == page_index)
    return false;
  // A GPU-only retained raster is sufficient when its same-page preview is
  // already valid. Do not retry the same failed zoom every draw.
  if (cbz_state->current_source.retained_zoom_index >= zoom_index &&
      CbzSourceRenderable(cbz_state->current_source, page_index, zoom_index,
                          decode_target_w, decode_target_h) &&
      CbzPreviewCacheValid(cbz_state->current_preview, page_index))
    return true;

  const auto preserve_failed_zoom = [&](const char *reason) {
    auto &source = cbz_state->current_source;
    // Never mislabel another page as the requested one. Keep a usable
    // same-page raster only after a denser request fails completely.
    if (cbz_state->djvu || source.page != page_index || source.zoom_index < 0 ||
        zoom_index <= source.zoom_index || zoom_index <= source.requested_zoom_index ||
        !CbzSourceRenderable(source, page_index, source.zoom_index,
                             decode_target_w, decode_target_h) ||
        (source.bitmap.pixels.empty() &&
         !CbzPreviewCacheValid(cbz_state->current_preview, page_index)))
      return false;
    source.retained_zoom_index = zoom_index;
    cbz_state->failed_page = -1;
    cbz_state->permanent_failed_page = -1;
    cbz_state->logged_failed_page = -1;
    cbz_state->last_error.clear();
    audit19::readerLog("r09_zoom_retained", page_index, "zoom=%d reason=%s",
                       zoom_index, reason ? reason : "");
    return true;
  };

  // R09-OPT-FINAL: in Dual Screen a promoted prefetch/retained bitmap is
  // already a complete match for the requested zoom. Skip the decode.
  if (cbz_state->dual_screen_active &&
      CbzBitmapCacheValid(cbz_state->current_interactive, page_index,
                          zoom_index)) {
    if (audit19::logging23())
      audit19::readerLog("r09_cache", page_index, "hit=2 slot=interactive zoom=%d",
                         zoom_index);
    return true;
  }

  if(manga_online::IsVirtual(cbz_state->archive_path) && cbz_state->worker){
    cbz_state->requested=page_index;
    return false;
  }
  fixed_perf::Timer perf_read(&cbz_state->entries, page_index, zoom_index, "cbz.read_zip");
  std::vector<unsigned char> archive_bytes;
  manga_online::EncodedBytes online_bytes;
  const bool online = manga_online::IsVirtual(cbz_state->archive_path);
  bool read_ok = true, read_cancelled = false;
  // DjVu pages are decoded from the open document, not read from an archive.
  if (!cbz_state->djvu) {
    const auto &entry=cbz_state->entries[(size_t)page_index];
    if (online) {
      // The decoded page and preview outlive the compressed bytes, but MuPDF
      // releases its borrowed input before returning. Pin the immutable cache
      // payload until then rather than allocating and copying it again.
      // Keep at most one idle HTTPS connection per synchronous chapter.
      if (!cbz_state->sync_online_connection)
        cbz_state->sync_online_connection=new(std::nothrow) manga_online::Connection;
      // If the tiny chapter-owned allocation fails, the one-shot transport
      // still has a cancel hook. Never turn low memory into an uncancellable wait.
      manga_online::Connection fallback;
      auto* transport=cbz_state->sync_online_connection?cbz_state->sync_online_connection:&fallback;
      transport->singleIdle=true;
      transport->mainCancel=&CbzForegroundCancelled;
      read_ok=manga_online::ReadEncoded(entry,&online_bytes,
          format_limits::kMaxCbzPageEntryBytes,nullptr,transport) && online_bytes;
      read_cancelled=transport->wasCancelled;
    } else {
      read_ok=cbz_state->archive_reader.Read(cbz_state->archive_path,entry,
          &archive_bytes,format_limits::SafeLocalCbzEntryBytes(cbz_state->is_new_3ds));
    }
  }
  if (!read_ok) {
    perf_read.End(0);
    const char *reason = online ? (read_cancelled?"Page request cancelled":"Network or decode failed") : GetLastCbzArchiveError();
    if (preserve_failed_zoom(reason)) return true;
    cbz_state->last_error = reason;
    cbz_state->failed_page = page_index;
    cbz_state->permanent_failed_page =
        !online && (cbz_state->last_error == "zip entry CRC mismatch" ||
                    cbz_state->last_error == "zip entry rejected by size limits")
            ? page_index : -1;
    return false;
  }
  const auto &bytes=online_bytes.vec?*online_bytes.vec:archive_bytes;
  const unsigned char* raw=online_bytes.text?online_bytes.data():nullptr;
  const size_t encoded_size=online?online_bytes.size():archive_bytes.size();

  perf_read.End(1, encoded_size);
  fixed_perf::Timer perf_decode(&cbz_state->entries, page_index, zoom_index, "cbz.decode");
  CbzDecodedPage decoded;
  int used_zoom_index = -1;
  const bool make_preview = !CbzPreviewCacheValid(cbz_state->current_preview, page_index);
  fixed_layout_gpu::DecodedUpload upload(gpu_text, cbz_state->current_source.generation + 1,
      make_preview ? cbz_state->target_bottom_width - 2 * fixed_layout_preview::kPadding : 0,
      make_preview ? cbz_state->target_bottom_height - 2 * fixed_layout_preview::kPadding : 0,
      cbz_state->current_source.page == page_index
          ? nullptr : &cbz_state->current_source.gpu);
  const auto sink = upload.Sink();
  // The profile sets the minimum sample density independently of display zoom.
  const auto &quality=manga_reader::options();
  const int floor=quality.floorIndex(cbz_state->wide_top_screen);
  const int decode_zoom_index=cbz_state->djvu ? std::max(zoom_index,4) :
      std::max(zoom_index,floor);
  const int ink=cbz_state->djvu?0:quality.strength();
  upload.ink=ink;
  const u64 decode_started_ms = audit19::logging23() ? osGetTime() : 0;
  const bool decoded_ok =
      cbz_state->djvu
          ? DecodeDjvuPage(cbz_state->djvu, page_index, decode_zoom_index,
                           decode_target_w, decode_target_h, &decoded,
                           &used_zoom_index)
          : DecodeCbzPageImageWithFallback(
                bytes, decode_zoom_index, decode_target_w, decode_target_h,
                &decoded, &used_zoom_index,
                &cbz_state->decode_context,
                gpu_text && !cbz_state->offline_cache_mode && !manga_online::IsVirtual(cbz_state->archive_path) && debug_runtime::ForceSynchronousCbzDecode() ? &sink
                                                                       : NULL, manga_online::IsVirtual(cbz_state->archive_path),raw,encoded_size);
  if (audit19::logging23()) {
    const u64 decode_ms = decode_started_ms && osGetTime() >= decode_started_ms
                              ? osGetTime() - decode_started_ms : 0;
    audit19::readerLog("r09_decode", page_index,
                       "mode=%d ms=%llu ok=%d target=%dx%d floor=%d",
                       cbz_state->dual_screen_active ? 3
                           : (manga_reader::options().book_view ? 2 : 0),
                       (unsigned long long)decode_ms, decoded_ok ? 1 : 0,
                       decode_target_w, decode_target_h, decode_zoom_index);
  }
  if (!decoded_ok) {
    perf_decode.End(0, encoded_size);
    const char *reason = cbz_state->djvu ? cbz_state->djvu->LastError()
                                            : GetLastCbzDecodeError();
    if (preserve_failed_zoom(reason)) return true;
    cbz_state->last_error = reason;
    cbz_state->failed_page = page_index;
    cbz_state->permanent_failed_page =
        !online && !cbz_state->djvu && !CbzDecodeCanRetryLowerZoom()
            ? page_index : -1;
    return false;
  }

  // If a denser request succeeds only at a coarser density than the
  // same-page image already resident, do not replace good samples with worse
  // ones. A same-page GPU upload uses an independent texture, so this also
  // leaves the previous GPU raster intact.
  const auto &prior = cbz_state->current_source;
  const auto &candidate = decoded.source_bitmap;
  if (used_zoom_index < decode_zoom_index &&
      prior.original_width == decoded.original_width &&
      prior.original_height == decoded.original_height &&
      prior.bitmap.width >= candidate.width &&
      prior.bitmap.height >= candidate.height &&
      (prior.bitmap.width > candidate.width ||
       prior.bitmap.height > candidate.height) &&
      preserve_failed_zoom("lower-density fallback")) {
    perf_decode.End(1, encoded_size, candidate.width, candidate.height);
    return true;
  }

  // No borrowed image references remain after the synchronous decoder.
  const size_t compressed_bytes=encoded_size;
  online_bytes.reset();
  std::vector<unsigned char>().swap(archive_bytes);
  if(ink && !decoded.source_bitmap.pixels.empty()) {
    auto &b=decoded.source_bitmap;
    manga_detail::sharpen(b.pixels.data(),b.pixels.size(),b.width,b.height,ink);
  }
  perf_decode.End(1, compressed_bytes, decoded.source_bitmap.width, decoded.source_bitmap.height);
  cbz_state->failed_page = -1;
  cbz_state->permanent_failed_page = -1;
  cbz_state->logged_failed_page = -1;
  cbz_state->last_error.clear();
  ResetCbzPageBitmap(&cbz_state->current_source);
  cbz_state->current_source.page = page_index;
  cbz_state->current_source.zoom_index = used_zoom_index;
  cbz_state->current_source.requested_zoom_index = decode_zoom_index;
  cbz_state->current_source.original_width = decoded.original_width;
  cbz_state->current_source.original_height = decoded.original_height;
  cbz_state->current_source.bitmap.width = decoded.source_bitmap.width;
  cbz_state->current_source.bitmap.height = decoded.source_bitmap.height;
  cbz_state->current_source.bitmap.pixels.swap(decoded.source_bitmap.pixels);
  cbz_state->page_width = (float)std::max(1, decoded.original_width);
  cbz_state->page_height = (float)std::max(1, decoded.original_height);
  cbz_state->current_source.gpu = std::move(upload.texture);
  cbz_state->gpu_draw_failed = upload.attempted && !cbz_state->current_source.gpu.Valid();
  if (!upload.preview.empty()) {
    auto &preview = cbz_state->current_preview;
    preview.page = page_index;
    preview.zoom_index = -1;
    preview.bitmap_width = upload.preview_width;
    preview.bitmap_height = upload.preview_height;
    preview.pixels.swap(upload.preview);
  }
  return true;
}

bool EnsureCbzPreviewCache(Book::CbzState *cbz_state, int page_index,
                           Text *gpu_text = NULL) {
  if (!cbz_state)
    return false;
  PromoteCbzAdjacentSlotIfMatching(cbz_state, page_index);
  if (CbzPreviewCacheValid(cbz_state->current_preview, page_index))
    return true;
  cbz_state->preview_panel.valid = false;
  // Synchronous drawing needs both caches before presenting. Decode once at
  // the requested zoom so the preview and interactive view share the source.
  const int source_zoom = debug_runtime::ForceSynchronousCbzDecode()
                              ? cbz_state->viewport.zoom_index : 0;
  if (!EnsureCbzSourceLoaded(cbz_state, page_index, source_zoom, gpu_text))
    return false;

  if (CbzPreviewCacheValid(cbz_state->current_preview, page_index))
    return true;
  const pdf_view_utils::PreviewLayout preview_layout =
      pdf_view_utils::ComputePreviewLayout(
          cbz_state->page_width, cbz_state->page_height,
          cbz_state->target_bottom_width -
              2 * fixed_layout_preview::kPadding,
          cbz_state->target_bottom_height -
              2 * fixed_layout_preview::kPadding);
  fixed_perf::Timer perf_scale(&cbz_state->entries, page_index, cbz_state->viewport.zoom_index, "cbz.scale_preview");
  CbzBitmap scaled;
  if (!ScaleCbzBitmap(cbz_state->current_source.bitmap,
                      std::max(1, preview_layout.width),
                      std::max(1, preview_layout.height), true, &scaled)) {
    perf_scale.End(0);
    return false;
  }
  perf_scale.End(1, scaled.pixels.size()*sizeof(u16), scaled.width, scaled.height);

  cbz_state->current_preview.page = page_index;
  cbz_state->current_preview.zoom_index = -1;
  cbz_state->current_preview.bitmap_width = scaled.width;
  cbz_state->current_preview.bitmap_height = scaled.height;
  cbz_state->current_preview.pixels.swap(scaled.pixels);
  return true;
}

bool EnsureCbzInteractiveCache(Book::CbzState *cbz_state, int page_index,
                               Text *gpu_text = NULL) {
  if (!cbz_state)
    return false;
  PromoteCbzAdjacentSlotIfMatching(cbz_state, page_index);
  if (CbzBitmapCacheValid(cbz_state->current_interactive, page_index,
                          cbz_state->viewport.zoom_index)) {
    return true;
  }
  if (!EnsureCbzSourceLoaded(cbz_state, page_index, cbz_state->viewport.zoom_index, gpu_text))
    return false;

  const int sample = std::max(cbz_state->viewport.zoom_index,manga_reader::options().floorIndex(cbz_state->wide_top_screen));
  int target_w = 0, target_h = 0;
  CbzDecodeTarget(*cbz_state, sample, &target_w, &target_h);
  // Draw the decoded source directly, including an accepted lower-resolution
  // memory fallback, instead of allocating and scaling a second bitmap.
  if ((debug_runtime::ForceSynchronousCbzDecode() && !(cbz_state->worker && manga_online::IsVirtual(cbz_state->archive_path))) &&
      CbzSourceValid(cbz_state->current_source, page_index,
                     cbz_state->viewport.zoom_index, target_w, target_h))
    return true;

  const float fit_scale =
      std::min((float)target_w / std::max(1.0f, cbz_state->page_width),
               (float)target_h / std::max(1.0f, cbz_state->page_height));
  const float zoom = pdf_view_utils::MangaZoomForIndex(sample);
  const int target_width = std::max(
      1, std::min(cbz_state->current_source.bitmap.width,
                  (int)(cbz_state->page_width * fit_scale * zoom + 0.5f)));
  const int target_height = std::max(
      1, std::min(cbz_state->current_source.bitmap.height,
                  (int)(cbz_state->page_height * fit_scale * zoom + 0.5f)));

  fixed_perf::Timer perf_scale(&cbz_state->entries, page_index, cbz_state->viewport.zoom_index, "cbz.scale_interactive");
  CbzBitmap scaled;
  // The interactive cache is for drag/page-turn responsiveness, not final
  // quality. Use the fast scaler here and keep HQ filtering only at blit time
  // when the viewer is idle.
  if (!ScaleCbzBitmap(cbz_state->current_source.bitmap, target_width,
                      target_height, true, &scaled)) {
    perf_scale.End(0);
    return false;
  }
  perf_scale.End(1, scaled.pixels.size()*sizeof(u16), scaled.width, scaled.height);

  cbz_state->current_interactive.page = page_index;
  cbz_state->current_interactive.zoom_index = cbz_state->viewport.zoom_index;
  cbz_state->current_interactive.bitmap_width = scaled.width;
  cbz_state->current_interactive.bitmap_height = scaled.height;
  cbz_state->current_interactive.pixels.swap(scaled.pixels);
  return true;
}

bool BlitCbzViewport(Text *ts, u16 *screen, int logical_height,
                     int draw_width, int draw_height,
                     const std::vector<u16> &pixels,
                     int bitmap_width, int bitmap_height,
                     const pdf_view_utils::NormalizedRect &viewport,
                     bool high_quality_filter) {
  if (!ts || !screen || bitmap_width <= 0 || bitmap_height <= 0 ||
      pixels.empty())
    return false;

  const int crop_x = std::max(
      0, std::min(bitmap_width - 1,
                  (int)(viewport.left * bitmap_width + 0.5f)));
  const int crop_y = std::max(
      0, std::min(bitmap_height - 1,
                  (int)(viewport.top * bitmap_height + 0.5f)));
  const int crop_w = std::max(
      1, std::min(bitmap_width - crop_x,
                  (int)(viewport.width * bitmap_width + 0.5f)));
  const int crop_h = std::max(
      1, std::min(bitmap_height - crop_y,
                  (int)(viewport.height * bitmap_height + 0.5f)));

  const pdf_view_utils::PreviewLayout layout =
      pdf_view_utils::ComputePreviewLayout((float)crop_w, (float)crop_h,
                                           draw_width, draw_height);

  fixed_layout_blit_utils::BlitRgb565BitmapScaledCrop(
      ts, screen, logical_height, layout.x, layout.y, layout.width,
      layout.height, pixels,
      bitmap_width, bitmap_height, crop_x, crop_y, crop_w, crop_h,
      high_quality_filter);
  return true;
}

bool BlitCbzCacheViewport(Text *ts, u16 *screen, int logical_height,
                          int draw_width, int draw_height,
                          const Book::CbzState::BitmapCache &cache,
                          const pdf_view_utils::NormalizedRect &viewport,
                          bool high_quality_filter) {
  return BlitCbzViewport(ts, screen, logical_height, draw_width, draw_height,
                         cache.pixels, cache.bitmap_width, cache.bitmap_height,
                         viewport, high_quality_filter);
}

void DrawCbzPreviewPanel(Book *book, Text *ts,
                         Book::CbzState *cbz_state,
                         int page_index,
                         const pdf_view_utils::PreviewLayout &preview_layout,
                         const pdf_view_utils::NormalizedRect &viewport) {
  if (!book || !ts || !cbz_state)
    return;

  const int viewport_x =
      preview_layout.x + (int)(viewport.left * preview_layout.width + 0.5f);
  const int viewport_y =
      preview_layout.y + (int)(viewport.top * preview_layout.height + 0.5f);
  const int viewport_w =
      std::max(1, (int)(viewport.width * preview_layout.width + 0.5f));
  const int viewport_h =
      std::max(1, (int)(viewport.height * preview_layout.height + 0.5f));
  const fixed_layout_preview_panel::Rect viewport_rect = {
      viewport_x, viewport_y, viewport_w, viewport_h};
  fixed_layout_preview_panel::Draw(
      book, ts, &cbz_state->preview_panel,
      cbz_state->current_preview.pixels.data(),
      cbz_state->current_preview.pixels.size(),
      cbz_state->current_preview.bitmap_width,
      cbz_state->current_preview.bitmap_height,
      page_index, cbz_state->viewport.zoom_index,
      ts->IsWideTopScreenActive(), preview_layout, viewport_rect);
}

bool HasCbzNeighborPending(const Book::CbzState *cbz_state, int page_index) {
  if (!cbz_state || cbz_state->page_count == 0)
    return false;
  const int next = page_index + 1;
  if (next < (int)cbz_state->page_count && cbz_state->failed_page != next &&
      !(cbz_state->next_slot.page == next &&
        CbzPreviewCacheValid(cbz_state->next_slot.preview, next) &&
        CbzBitmapCacheValid(cbz_state->next_slot.interactive, next,
                            cbz_state->viewport.zoom_index))) {
    return true;
  }
  const int prev = page_index - 1;
  if (prev >= 0 && cbz_state->failed_page != prev &&
      !(cbz_state->prev_slot.page == prev &&
        CbzPreviewCacheValid(cbz_state->prev_slot.preview, prev) &&
        CbzBitmapCacheValid(cbz_state->prev_slot.interactive, prev,
                            cbz_state->viewport.zoom_index))) {
    return true;
  }
  // R09-BOOKVIEW: keep the deferred pump alive while the next pair's first
  // page is still absent from the speculative slots.
  if (manga_reader::options().book_view && cbz_state->worker) {
    const int after = page_index + 2;
    if (after < (int)cbz_state->page_count &&
        cbz_state->failed_page != after) {
      bool cached = cbz_state->hasRecent14(after);
      for (const auto &slot : cbz_state->future)
        if (slot.page == after &&
            CbzBitmapCacheValid(slot.interactive, after,
                                cbz_state->viewport.zoom_index)) {
          cached = true;
          break;
        }
      if (!cached)
        return true;
    }
  }
  return false;
}

} // namespace

void Book::ResetCbzTransientViewState(bool restart_worker) {
  if (!IsCbz() || !cbz_state)
    return;

  cbz_state->preview_panel.valid = false;
  cbz_state->viewport.interaction_active = false;
  cbz_state->draw_target13=-1;cbz_state->draw_pending13=false;
  cbz_state->preload_pending = false;
  cbz_state->promote_hit = -1;
  cbz_state->zoom_request_ms = 0;
  cbz_state->bookview_draw.Reset();
  cbz_state->dual_draw.Reset();
  cbz_state->bookview_draws = 0;
  cbz_state->dual_draws = 0;
  cbz_state->viewport.center_x = 0.5f;
  cbz_state->viewport.center_y = 0.5f;
  ResetCbzFailureState();
  ResetCbzPageBitmap(&cbz_state->current_source);
  ResetCbzBitmapCache(&cbz_state->current_preview);
  ResetCbzBitmapCache(&cbz_state->current_interactive);
  ResetCbzAdjacentSlot(&cbz_state->prev_slot);
  ResetCbzAdjacentSlot(&cbz_state->second_prev);
  ResetCbzAdjacentSlot(&cbz_state->next_slot);
  cbz_state->recent14.clear();cbz_state->future.clear();cbz_state->attempted.clear();cbz_state->requested=-1;

  if (!restart_worker)
    return;

  // A true HOME suspend has signalled shutdown and must still join.
  if(cbz_state->opening15&&cbz_state->worker&&cbz_state->worker->job_submitted&&
     cbz_state->worker->job_page_index==(int)GetPosition()&&
     GetPosition()<cbz_state->entries.size() &&
     cbz_state->worker->job_archive_path==cbz_state->archive_path &&
     cbz_state->worker->job_entry.path==cbz_state->entries[GetPosition()].path &&
     RetainOnlineWorker20(cbz_state)){
    cbz_state->requested=(int)GetPosition();
    audit19::event("transient_kept",GetPosition());return;
  }
  audit19::eventf("transient_restart",GetPosition(),"shutdown_signalled=%d",
    cbz_state->worker&&__atomic_load_n(&cbz_state->worker->shutdown_requested,__ATOMIC_ACQUIRE)?1:0);
  ShutdownCbzWorker(cbz_state);
  ResetCbzDecodeContext(&cbz_state->decode_context);
  // Reopen lazily after HOME/resume instead of reusing an old SD handle.
  cbz_state->archive_reader.Close();
  if (cbz_state->djvu)
    cbz_state->djvu->Suspend();
  InitCbzWorker(cbz_state);
}

static bool QueueStream04(Text *ts,fixed_layout_gpu::TextureCache &texture,
    uint64_t generation,const std::vector<u16> &pixels,int w,int h,
    const pdf_view_utils::NormalizedRect &vp,int tw,int th,size_t budget=4u*1024u*1024u){
  if(w<=0 || h<=0 || pixels.size()!=(size_t)w*h)return false;
  if(!texture.Matches(generation)){
    std::vector<fixed_layout_tiles::Tile> plan;
    size_t bytes=0;
    if(!fixed_layout_tiles::BuildGrid(w,h,&plan,&bytes) || bytes>budget)return false;
    if(!texture.Upload(ts,pixels.data(),pixels.size(),w,h,w,generation))return false;
  }
  const auto dst=pdf_view_utils::ComputePreviewLayout(
      std::max(1,(int)(vp.width*w+.5f)),std::max(1,(int)(vp.height*h+.5f)),tw,th);
  return fixed_layout_gpu::Queue(ts,texture,{0,0,1,1},
      {vp.left,vp.top,vp.width,vp.height},
      {(float)dst.x,(float)dst.y,(float)dst.width,(float)dst.height});
}

namespace {

// R09-BOOKVIEW: locate a decoded page in any resident slot without decoding.
// Returns true when at least the preview (full page, low resolution) exists.
struct BookViewSlot {
  const Book::CbzState::BitmapCache *preview;
  const Book::CbzState::BitmapCache *interactive;
  float page_width;
  float page_height;
};

bool FindBookViewSlot(const Book::CbzState *s, int page, BookViewSlot *out) {
  if (!s || !out || page < 0 || page >= (int)s->page_count)
    return false;
  auto take = [&](const Book::CbzState::AdjacentSlot &slot) {
    if (slot.page != page || !CbzPreviewCacheValid(slot.preview, page))
      return false;
    out->preview = &slot.preview;
    out->interactive =
        (!slot.interactive.pixels.empty() &&
         slot.interactive.page == page && slot.interactive.bitmap_width > 0)
            ? &slot.interactive
            : NULL;
    out->page_width = slot.page_width;
    out->page_height = slot.page_height;
    return true;
  };
  if (take(s->next_slot))
    return true;
  if (take(s->prev_slot))
    return true;
  if (take(s->second_prev))
    return true;
  for (const auto &slot : s->future) {
    if (take(slot))
      return true;
  }
  for (const auto &slot : s->recent14) {
    if (take(slot))
      return true;
  }
  return false;
}

// R09D-BOOKVIEW: true when the page is resident in any slot with a valid
// preview. The pair partner is published into next_slot by the worker, which
// no current-page cache promotion can observe.
bool CbzBookViewPartnerResident(const Book::CbzState *s, int page) {
  BookViewSlot slot = {NULL, NULL, 0.0f, 0.0f};
  return FindBookViewSlot(s, page, &slot);
}

// R09-OPT-FINAL: resident check for offline Dual Screen. Unlike Book View it
// also accepts a retained slot with only the full-resolution interactive
// bitmap (the sync Dual path has no preview cache).
bool CbzOfflinePageResident(const Book::CbzState *s, int page) {
  if (!s || page < 0)
    return false;
  const int zoom = s->viewport.zoom_index;
  if (s->current_source.page == page && !s->current_source.bitmap.pixels.empty())
    return true;
  if (CbzPreviewCacheValid(s->current_preview, page) ||
      CbzBitmapCacheValid(s->current_interactive, page, zoom))
    return true;
  auto slot_ok = [&](const Book::CbzState::AdjacentSlot &slot) {
    if (slot.page != page)
      return false;
    if (CbzPreviewCacheValid(slot.preview, page))
      return true;
    if (CbzBitmapCacheValid(slot.interactive, page, zoom))
      return true;
    return slot.interactive.page == page && !slot.interactive.pixels.empty();
  };
  if (slot_ok(s->next_slot) || slot_ok(s->prev_slot) ||
      slot_ok(s->second_prev))
    return true;
  for (const auto &slot : s->future)
    if (slot_ok(slot))
      return true;
  for (const auto &slot : s->recent14)
    if (slot_ok(slot))
      return true;
  return false;
}

// Next page that should be prefetched in offline Book View, or -1.
int OfflineBookViewPrefetchTarget(const Book::CbzState *s, int current) {
  if (!s)
    return -1;
  const int count = (int)s->page_count;
  if (current < 0 || current + 2 >= count)
    return -1;
  const int top = current + 2;
  const int partner = current + 3;
  const bool top_ready =
      s->failed_page == top || CbzBookViewPartnerResident(s, top);
  const bool partner_ready = partner >= count ||
                             s->failed_page == partner ||
                             CbzBookViewPartnerResident(s, partner);
  return offline_prefetch::NextBookViewPairPage(current, count, top_ready,
                                                partner_ready);
}

// Next page that should be prefetched in offline Dual Screen, or -1.
int OfflineDualPrefetchTarget(const Book::CbzState *s, int current) {
  if (!s)
    return -1;
  const int count = (int)s->page_count;
  const int next = current + 1;
  const int prev = current - 1;
  const bool next_ready =
      next >= count || s->failed_page == next || CbzOfflinePageResident(s, next);
  const bool prev_ready =
      prev < 0 || s->failed_page == prev || CbzOfflinePageResident(s, prev);
  return offline_prefetch::NextDualPage(current, count, next_ready, prev_ready);
}

// Store a speculative slot in the bounded future cache (4 MB cap).
bool KeepOfflineFutureSlot(Book::CbzState *s,
                           Book::CbzState::AdjacentSlot &slot, int current) {
  if (!s)
    return false;
  if (slot.page <= current + 1 || slot.page > current + 6 ||
      slot.zoom_index != s->viewport.zoom_index)
    return false;
  // Smaller cap than the online worker cache: offline prefetch only needs the
  // next pair, and keeps RAM headroom on Old 3DS.
  const size_t cap = 2u * 1024u * 1024u;
  const size_t bytes =
      (slot.preview.pixels.capacity() + slot.interactive.pixels.capacity()) *
      sizeof(u16);
  if (bytes > cap)
    return false;
  auto &cache = s->future;
  cache.remove_if([&](const Book::CbzState::AdjacentSlot &v) {
    return v.page <= current + 1 || v.page > current + 6 ||
           v.zoom_index != s->viewport.zoom_index || v.page == slot.page;
  });
  auto it = cache.begin();
  while (it != cache.end() && it->page < slot.page)
    ++it;
  cache.insert(it, std::move(slot));
  size_t total = 0;
  for (const auto &v : cache)
    total += (v.preview.pixels.capacity() + v.interactive.pixels.capacity()) *
             sizeof(u16);
  while (total > cap && !cache.empty()) {
    total -= (cache.back().preview.pixels.capacity() +
              cache.back().interactive.pixels.capacity()) * sizeof(u16);
    cache.pop_back();
  }
  return true;
}

// Decode at most one nearby page for offline Book View / Dual Screen.
// Returns true only when the visible pair/page changed (partner arrival);
// speculative prefetch returns false so the main loop does not redraw.
bool PumpOfflinePrefetch(Book::CbzState *s, int current, bool book_view_mode,
                         bool dual_selected) {
  if (!s || s->djvu || s->worker || manga_online::IsVirtual(s->archive_path))
    return false;
  if (book_view_mode) {
    if (book_view_utils::HasPairPartner(current, (int)s->page_count) &&
        CbzPreviewCacheValid(s->current_preview, current) &&
        !CbzBookViewPartnerResident(s, current + 1)) {
      if (!LoadCbzBookViewPartner(s, current + 1, &s->next_slot))
        return false;
      return true;
    }
    const int target = OfflineBookViewPrefetchTarget(s, current);
    if (target < 0)
      return false;
    Book::CbzState::AdjacentSlot slot;
    if (!LoadCbzOfflinePrefetchSlot(s, target, &slot))
      return false;
    if (!KeepOfflineFutureSlot(s, slot, current))
      ResetCbzAdjacentSlot(&slot);
    return false;
  }
  if (dual_selected) {
    const int target = OfflineDualPrefetchTarget(s, current);
    if (target < 0)
      return false;
    Book::CbzState::AdjacentSlot slot;
    if (!LoadCbzOfflinePrefetchSlot(s, target, &slot))
      return false;
    if (target == current + 1) {
      ResetCbzAdjacentSlot(&s->next_slot);
      s->next_slot = std::move(slot);
    } else if (target == current - 1) {
      ResetCbzAdjacentSlot(&s->prev_slot);
      s->prev_slot = std::move(slot);
    } else if (!KeepOfflineFutureSlot(s, slot, current)) {
      ResetCbzAdjacentSlot(&slot);
    }
    return false;
  }
  return false;
}

bool BlitBookViewPage(Text *ts, u16 *screen, int width, int height,
                      const Book::CbzState::BitmapCache *cache,
                      const CbzBitmap *source) {
  ts->SetScreen(screen);
  ts->ClearScreen();
  const pdf_view_utils::NormalizedRect full = {0.0f, 0.0f, 1.0f, 1.0f};
  if (source && source->width > 0 && source->height > 0 &&
      !source->pixels.empty())
    return BlitCbzViewport(ts, screen, height, width, height, source->pixels,
                           source->width, source->height, full, true);
  if (cache && cache->bitmap_width > 0 && cache->bitmap_height > 0 &&
      !cache->pixels.empty())
    return BlitCbzCacheViewport(ts, screen, height, width, height, *cache,
                                full, true);
  return false;
}

// Only temporary waiting surfaces use Nocturne's opening palette. Restore
// the reader's actual theme before a ready bitmap or the next HUD is drawn.
void DrawCbzWaitingScreens(Text *ts, Book::CbzState *s,
                           bool top, bool bottom,
                           const char *top_message, const char *bottom_message) {
  ScopedTextRenderState saved(ts);
  s->loading_placeholder = true;
  ts->SetStyle(TEXT_STYLE_BROWSER);
  ts->SetColorMode(1);
  const auto draw = [&](u16 *screen, const char *message) {
    ts->SetScreen(screen);
    ts->ClearScreen();
    if (message) {
      ts->SetPen(14, 28);
      ts->PrintString(message);
    }
  };
  if (top) draw(ts->screenleft, top_message);
  if (bottom) draw(ts->screenright, bottom_message);
}

void DrawBookViewLoading(Text *ts, Book::CbzState *s, u16 *screen,
                         int page, int count) {
  char message[64];
  snprintf(message, sizeof(message), m3::readercopy::Current(true,"Loading page %d / %d..."), page + 1,
           count);
  DrawCbzWaitingScreens(ts, s, screen == ts->screenleft,
                       screen == ts->screenright, message, message);
}

void DrawBookViewError(Text *ts, u16 *screen, int page, int count,
                       const std::string &reason) {
  // A corrupt/unavailable page must not flash a white screen at night.
  // Restore the reader palette immediately so a valid partner page and HUD
  // still use the selected theme.
  ScopedTextRenderState saved(ts);
  ts->SetStyle(TEXT_STYLE_BROWSER);
  ts->SetColorMode(1);
  ts->margin.bottom=0;
  char message[96];
  snprintf(message, sizeof(message), m3::readercopy::Current(true,"Page error %d / %d"), page + 1, count);
  ts->SetScreen(screen);
  ts->ClearScreen();
  ts->SetPen(14, 28);
  ts->PrintString(message);
  if (!reason.empty()) {
    ts->SetPen(14, 46);
    ts->PrintString(m3::readercopy::CurrentError(true,reason.c_str()));
  }
}

// R09-FINAL: one page extended across both landscape screens. The physical
// layout uses a common 320-pixel-wide virtual canvas centered on the wide top
// screen, with a small overlap band across the hinge. Both slices come from
// the same page bitmap and viewport, so the page has one uniform scale, its
// correct aspect ratio and no accidental cropping.
void DrawCbzDualScreen(Book *book, Text *ts, Book::CbzState *s,
                       int page_index) {
  ScopedTextRenderState saved(ts);
  ts->SetStyle(TEXT_STYLE_BROWSER);
  ts->margin.bottom = 0;
  if (fixed_layout_gpu::Active(ts))
    fixed_layout_gpu::Software(ts, false);

  const u64 draw_started = audit19::logging23() ? osGetTime() : 0;
  const bool online = manga_online::IsVirtual(s->archive_path);
  const bool sync_path =
      debug_runtime::ForceSynchronousCbzDecode() && !(s->worker && online);
  const int floor = manga_reader::options().floorIndex(s->wide_top_screen);
  const int sample = std::max(s->viewport.zoom_index, floor);
  int target_w = 0, target_h = 0;
  CbzDecodeTarget(*s, sample, &target_w, &target_h);
  // R09-OPT-FINAL: reuse a prefetched or recently seen page before decoding.
  s->promote_hit = -1;
  if (sync_path)
    PromoteCbzAdjacentSlotIfMatching(s, page_index);

  bool source_ready = false;
  bool have_data = false;
  if (sync_path) {
    // Both slices need resident CPU pixels. Decoding into the single-top
    // GPU texture would consume the raster, leaving only the low-res preview
    // and forcing a second decode on subsequent frames. Keep one CPU bitmap.
    have_data = EnsureCbzSourceLoaded(s, page_index, s->viewport.zoom_index, nullptr);
    source_ready = have_data && CbzSourceValid(s->current_source, page_index,
                                               s->viewport.zoom_index,
                                               target_w, target_h);
  } else {
    have_data = EnsureCbzPreviewCache(s, page_index, nullptr);
  }

  const dual_screen_utils::Geometry geo = dual_screen_utils::ComputeGeometry(
      s->target_top_width, s->target_top_height, s->target_bottom_width,
      s->target_bottom_height);
  const pdf_view_utils::NormalizedRect viewport =
      ComputeCurrentCbzViewport(s);
  s->viewport.center_x = viewport.left + viewport.width * 0.5f;
  s->viewport.center_y = viewport.top + viewport.height * 0.5f;

  if (!have_data && s->failed_page != page_index) {
    // Still loading: show progress on both screens and keep the worker busy.
    if (s->dual_wait_page != page_index) {
      s->dual_wait_page = page_index;
      s->dual_wait_ms = osGetTime();
      audit19::readerLog("r09_dual_wait", page_index, "online=%d",
                         online ? 1 : 0);
    }
    if (s->worker)
      PumpCbzPreloadWorker(s, page_index);
    char message[64];
    snprintf(message, sizeof(message), m3::readercopy::Current(true,"Loading page %d / %d..."),
             page_index + 1, (int)s->page_count);
    DrawCbzWaitingScreens(ts, s, true, true, message, message);
    m3::passage15().zoom = s->viewport.zoom_index;
    m3::shown12().shown(book->GetFileName(), page_index, s->page_count, false);
    return;
  }

  if (s->failed_page == page_index) {
    s->dual_wait_page = -1;
    s->dual_wait_ms = 0;
    DrawBookViewError(ts, ts->screenleft, page_index, (int)s->page_count,
                      s->last_error);
    DrawBookViewError(ts, ts->screenright, page_index, (int)s->page_count,
                      s->last_error);
    m3::passage15().zoom = s->viewport.zoom_index;
    m3::shown12().shown(book->GetFileName(), page_index, s->page_count, false);
    return;
  }

  // Pick one resident bitmap. Offline builds decode the source directly at
  // the requested sample; online builds use the worker's interactive cache
  // (or the preview while a denser zoom is in flight).
  const u16 *pixels = NULL;
  int bw = 0, bh = 0;
  bool from_source = false;
  int bitmap_kind=0; // 0 unavailable, 1 CPU source, 2 interactive, 3 preview
  if (sync_path && source_ready) {
    pixels = s->current_source.bitmap.pixels.data();
    bw = s->current_source.bitmap.width;
    bh = s->current_source.bitmap.height;
    from_source = true;bitmap_kind=1;
  } else if (CbzPreviewCacheValid(s->current_interactive, page_index)) {
    pixels = s->current_interactive.pixels.data();
    bw = s->current_interactive.bitmap_width;
    bh = s->current_interactive.bitmap_height;bitmap_kind=2;
  } else if (source_ready) {
    pixels = s->current_source.bitmap.pixels.data();
    bw = s->current_source.bitmap.width;
    bh = s->current_source.bitmap.height;
    from_source = true;bitmap_kind=1;
  } else if (CbzPreviewCacheValid(s->current_preview, page_index)) {
    pixels = s->current_preview.pixels.data();
    bw = s->current_preview.bitmap_width;
    bh = s->current_preview.bitmap_height;bitmap_kind=3;
  }

  dual_screen_utils::Slice slices[2];
  bool slices_ok = false;
  if (pixels && bw > 0 && bh > 0) {
    const float pw = s->page_width > 0.0f ? s->page_width : (float)bw;
    const float ph = s->page_height > 0.0f ? s->page_height : (float)bh;
    slices_ok = dual_screen_utils::ComputeSlices(
        geo, (int)std::lround(pw), (int)std::lround(ph),
        pdf_view_utils::MangaZoomForIndex(s->viewport.zoom_index),
        s->viewport.center_x, s->viewport.center_y, slices);
  }

  const bool has_interactive =
      CbzBitmapCacheValid(s->current_interactive, page_index,
                          s->viewport.zoom_index);
  const bool high_quality =
      !s->viewport.interaction_active || (has_interactive && s->is_new_3ds);

  auto draw_slice = [&](u16 *screen, int logical_h, int screen_w, int screen_h,
                        const dual_screen_utils::Slice &slice) -> bool {
    ts->SetScreen(screen);
    ts->ClearScreen();
    if (!slices_ok || !slice.visible || !pixels || bw <= 0 || bh <= 0)
      return false;
    int crop_x = (int)std::floor(slice.page_left * (float)bw + 0.5f);
    int crop_y = (int)std::floor(slice.page_top * (float)bh + 0.5f);
    crop_x = std::max(0, std::min(bw - 1, crop_x));
    crop_y = std::max(0, std::min(bh - 1, crop_y));
    int crop_w = (int)std::floor(slice.page_width * (float)bw + 0.5f);
    int crop_h = (int)std::floor(slice.page_height * (float)bh + 0.5f);
    crop_w = std::max(1, std::min(bw - crop_x, crop_w));
    crop_h = std::max(1, std::min(bh - crop_y, crop_h));
    int dx = std::max(0, std::min(screen_w, slice.x));
    int dy = std::max(0, std::min(screen_h, slice.y));
    int dw = std::min(slice.w, screen_w - dx);
    int dh = std::min(slice.h, screen_h - dy);
    if (dw < 1 || dh < 1)
      return false;
    fixed_layout_blit_utils::BlitRgb565BitmapScaledCrop(
        ts, screen, logical_h, dx, dy, dw, dh, pixels,
        (size_t)bw * (size_t)bh, bw, bh, crop_x, crop_y, crop_w, crop_h,
        high_quality);
    return true;
  };

  const bool top_drawn = draw_slice(ts->screenleft, s->target_top_height,
                                    s->target_top_width, s->target_top_height,
                                    slices[0]);
  const bool bottom_drawn = draw_slice(
      ts->screenright, s->target_bottom_height, s->target_bottom_width,
      s->target_bottom_height, slices[1]);
  const bool ready = top_drawn || bottom_drawn;
  if (ready && s->dual_wait_page >= 0) {
    audit19::readerLog("r09_dual_ready", page_index,
                       "wait_ms=%llu waited_page=%d",
                       (unsigned long long)(s->dual_wait_ms &&
                           osGetTime() >= s->dual_wait_ms
                               ? osGetTime() - s->dual_wait_ms
                               : 0),
                       s->dual_wait_page);
    s->dual_wait_page = -1;
    s->dual_wait_ms = 0;
  }

  if (s->worker)
    PumpCbzPreloadWorker(s, page_index);

  m3::passage15().zoom = s->viewport.zoom_index;
  m3::shown12().shown(book->GetFileName(), page_index, s->page_count, ready);

  const u64 draw_elapsed = draw_started && osGetTime() >= draw_started
                               ? osGetTime() - draw_started : 0;
  if (audit19::logging23()) {
    s->dual_draw.Add((u32)draw_elapsed);
    if (++s->dual_draws >= 120) {
      audit19::readerLog(
          "r09_render", page_index,
          "mode=3 n=%u median_ms=%u p95_ms=%u max_ms=%u over33=%u over50=%u",
          s->dual_draw.frames, s->dual_draw.MedianMs(), s->dual_draw.P95Ms(),
          s->dual_draw.max_ms, s->dual_draw.over33, s->dual_draw.over50);
      s->dual_draw.Reset();
      s->dual_draws = 0;
    }
    if (s->zoom_request_ms) {
      audit19::readerLog(
          "r09_zoom", page_index, "mode=3 zoom=%d ms=%llu",
          s->viewport.zoom_index,
          (unsigned long long)(osGetTime() >= s->zoom_request_ms
                                   ? osGetTime() - s->zoom_request_ms : 0));
      s->zoom_request_ms = 0;
    }
  }

  if (s->dual_logged_page != page_index ||
      s->dual_logged_zoom != s->viewport.zoom_index ||
      s->dual_logged_ready != ready || s->dual_logged_bitmap!=bitmap_kind ||
      s->dual_logged_w!=bw || s->dual_logged_h!=bh) {
    s->dual_logged_page = page_index;
    s->dual_logged_zoom = s->viewport.zoom_index;
    s->dual_logged_ready = ready;
    s->dual_logged_bitmap=bitmap_kind;s->dual_logged_w=bw;s->dual_logged_h=bh;
    audit19::readerLog(
        "r09_dual", page_index,
        "virtual=%dx%d top=%dx%d bottom=%dx%d zoom=%d slice_h=%d ready=%d "
        "source=%d online=%d count=%d render_ms=%llu cache=%d bitmap=%d size=%dx%d used_zoom=%d requested=%d",
        geo.virtual_w, geo.virtual_h, s->target_top_width,
        s->target_top_height, s->target_bottom_width, s->target_bottom_height,
        s->viewport.zoom_index, geo.overlap, ready ? 1 : 0,
        from_source ? 1 : 0, online ? 1 : 0, (int)s->page_count,
        (unsigned long long)draw_elapsed, s->promote_hit,bitmap_kind,bw,bh,
        from_source?s->current_source.zoom_index:s->current_interactive.zoom_index,
        s->viewport.zoom_index);
    if (ready)
      audit19::memory("r09_dual", page_index);
  }
}

// R09-BOOKVIEW: top screen = first page of the pair, bottom = second page.
// Both pages are fitted (contain) into their physical surface, never cropped
// or stretched. A missing partner shows a loading strip and does not block.
void DrawCbzBookView(Book *book, Text *ts, Book::CbzState *s, int page_index) {
  const book_view_utils::Pair pair =
      book_view_utils::ResolvePair(page_index, (int)s->page_count);
  ScopedTextRenderState saved(ts);
  ts->SetStyle(TEXT_STYLE_BROWSER);
  ts->margin.bottom = 0;

  // The pair is drawn by the software blitter so both screens can be filled
  // in one frame; the top-screen GPU stream only owns a single screen.
  if (fixed_layout_gpu::Active(ts))
    fixed_layout_gpu::Software(ts, false);

  const u64 draw_started = audit19::logging23() ? osGetTime() : 0;
  s->promote_hit = -1;
  // Book View also presents in software. If switching from a single-screen
  // GPU page, obtain CPU pixels once; keep the existing preview/partner path.
  EnsureCbzPreviewCache(s, pair.first, nullptr);
  if(debug_runtime::ForceSynchronousCbzDecode()&&!(s->worker&&manga_online::IsVirtual(s->archive_path)) &&
     !CbzPreviewCacheValid(s->current_interactive,pair.first) &&
     (s->current_source.page!=pair.first||s->current_source.bitmap.pixels.empty()))
    EnsureCbzSourceLoaded(s,pair.first,s->viewport.zoom_index,nullptr);

  // Top page: prefer the full source bitmap, then the interactive cache.
  const bool top_interactive_valid =
      CbzBitmapCacheValid(s->current_interactive, pair.first,
                           s->viewport.zoom_index) ||
      (CbzPreviewCacheValid(s->current_interactive, pair.first));
  const CbzBitmap *top_source =
      CbzSourceRenderable(s->current_source, pair.first, 0,
                          s->target_top_width, s->target_top_height)
          ? &s->current_source.bitmap
          : NULL;
  const Book::CbzState::BitmapCache *top_cache =
      top_interactive_valid ? &s->current_interactive
                            : (CbzPreviewCacheValid(s->current_preview, pair.first)
                                   ? &s->current_preview
                                   : NULL);
  const bool top_drawn = BlitBookViewPage(
      ts, ts->screenleft, s->target_top_width, s->target_top_height, top_cache,
      top_source);
  const bool top_permanent_error = !top_drawn &&
      s->failed_page == pair.first && s->permanent_failed_page == pair.first;
  if (!top_drawn) {
    if (s->failed_page == pair.first)
      DrawBookViewError(ts, ts->screenleft, pair.first, (int)s->page_count,
                        s->last_error);
    else
      DrawBookViewLoading(ts, s, ts->screenleft, pair.first, (int)s->page_count);
  }

  // Bottom page: reuse the resident prefetch slot. No second decoder and no
  // duplicate texture; the pair partner is the scheduler's +1 page.
  bool second_ready = false;
  if (pair.has_second) {
    BookViewSlot slot = {NULL, NULL, 0.0f, 0.0f};
    second_ready = FindBookViewSlot(s, pair.second, &slot);
    // The current build disables background workers for offline books, so
    // load the partner once here and keep it in the resident next slot.
    if (!second_ready && !s->worker &&
        !manga_online::IsVirtual(s->archive_path)) {
      if (LoadCbzBookViewPartner(s, pair.second, &s->next_slot)) {
        slot = BookViewSlot{NULL, NULL, 0.0f, 0.0f};
        second_ready = FindBookViewSlot(s, pair.second, &slot);
      }
    }
    if (second_ready) {
      const Book::CbzState::BitmapCache *cache =
          slot.interactive ? slot.interactive : slot.preview;
      second_ready = BlitBookViewPage(ts, ts->screenright,
                                      s->target_bottom_width,
                                      s->target_bottom_height, cache, NULL);
    }
    if (!second_ready) {
      // The deferred pump integrates the partner and redraws; failures show
      // the reason instead of an endless loading line.
      if (s->failed_page == pair.second)
        DrawBookViewError(ts, ts->screenright, pair.second,
                          (int)s->page_count, s->last_error);
      else
        DrawBookViewLoading(ts, s, ts->screenright, pair.second,
                            (int)s->page_count);
    }
  } else {
    ts->SetScreen(ts->screenright);
    ts->ClearScreen();
  }

  // R09D-BOOKVIEW: track how long the pair waits for its second page. The
  // state change below is the moment the page is actually presented.
  if (pair.has_second) {
    if (!second_ready) {
      if (s->bookview_wait_page != pair.second) {
        s->bookview_wait_page = pair.second;
        s->bookview_wait_ms = osGetTime();
        audit19::readerLog("r09_bookview_wait", pair.second,
                           "pair=%d online=%d", pair.first,
                           manga_online::IsVirtual(s->archive_path) ? 1 : 0);
      }
    } else {
      if (s->bookview_wait_page == pair.second && s->bookview_wait_ms)
        audit19::readerLog("r09_bookview_late", pair.second,
                           "pair=%d wait_ms=%llu", pair.first,
                           (unsigned long long)(osGetTime() - s->bookview_wait_ms));
      s->bookview_wait_page = -1;
      s->bookview_wait_ms = 0;
    }
  }

  // Report only the top page actually presented; pair navigation now uses
  // the same chapter-edge contract as Normal and Landscape.
  m3::passage15().zoom=s->viewport.zoom_index;
  if(top_drawn)m3::shown12().shown(book->GetFileName(),pair.first,s->page_count,true);
  else if(top_permanent_error)
    m3::shown12().shown(book->GetFileName(),pair.first,s->page_count,false);

  // Keep one speculative job running for the next pair.
  if (s->worker)
    PumpCbzPreloadWorker(s, pair.first);

  const u64 draw_elapsed = draw_started && osGetTime() >= draw_started
                               ? osGetTime() - draw_started : 0;
  if (audit19::logging23()) {
    s->bookview_draw.Add((u32)draw_elapsed);
    if (++s->bookview_draws >= 120) {
      audit19::readerLog(
          "r09_render", pair.first,
          "mode=2 n=%u median_ms=%u p95_ms=%u max_ms=%u over33=%u over50=%u",
          s->bookview_draw.frames, s->bookview_draw.MedianMs(),
          s->bookview_draw.P95Ms(), s->bookview_draw.max_ms,
          s->bookview_draw.over33, s->bookview_draw.over50);
      s->bookview_draw.Reset();
      s->bookview_draws = 0;
    }
  }

  if (s->bookview_first != pair.first || s->bookview_second != pair.second ||
      s->bookview_second_ready != second_ready) {
    s->bookview_first = pair.first;
    s->bookview_second = pair.second;
    s->bookview_second_ready = second_ready;
    audit19::readerLog(
        "r09_bookview", pair.first,
        "pair=%d+%d second_ready=%d count=%d top=%dx%d bottom=%dx%d "
        "orientation=%d zoom=%d output=%d render_ms=%llu cache=%d",
        pair.first, pair.second, second_ready ? 1 : 0, (int)s->page_count,
        s->target_top_width, s->target_top_height, s->target_bottom_width,
        s->target_bottom_height, (int)book->GetOrientation(),
        s->viewport.zoom_index, manga_reader::options().last_output,
        (unsigned long long)draw_elapsed, s->promote_hit);
    audit19::memory("r09_bookview", pair.first);
  }
}

} // namespace

void Book::DrawCurrentCbzView(Text *ts) {
  if (!ts || !IsCbz() || !cbz_state)
    return;

  cbz_state->loading_placeholder = false;
  if (cbz_state->page_count == 0)
    return;
  const bool measure_pan=cbz_state->viewport.interaction_active && audit19::logging23();
  const u64 pan_start=measure_pan?osGetTime():0;
  const bool wide = ts->IsWideTopScreenActive();
  manga_reader::options().last_output = wide ? 800 : 400;
  const bool density_changed = cbz_state->wide_top_screen != wide;
  if (density_changed) {
    cbz_state->gpu_draw_failed = false;
    cbz_state->wide_top_screen = wide;
  }

  const fixed_layout_screen::TargetDimensions top_dims =
      fixed_layout_screen::TargetDims((unsigned char)GetOrientation(), true);
  const fixed_layout_screen::TargetDimensions bottom_dims =
      fixed_layout_screen::TargetDims((unsigned char)GetOrientation(), false);
  if (density_changed || cbz_state->target_top_width != top_dims.width ||
      cbz_state->target_top_height != top_dims.height ||
      cbz_state->target_bottom_width != bottom_dims.width ||
      cbz_state->target_bottom_height != bottom_dims.height) {
    cbz_state->preview_panel.valid = false;
    if (cbz_state->target_top_width != top_dims.width || cbz_state->target_top_height != top_dims.height)
      fixed_layout_viewport_utils::ResetViewportForTargetChange(
        &cbz_state->viewport, pdf_view_utils::DefaultZoomIndex());
    const bool retain=RetainOnlineWorker20(cbz_state);
    audit19::eventf("target_change",GetPosition(),"top=%dx%d bottom=%dx%d retain=%d",
      top_dims.width,top_dims.height,bottom_dims.width,bottom_dims.height,retain?1:0);
    if(!retain)ShutdownCbzWorker(cbz_state);
    ResetCbzPageBitmap(&cbz_state->current_source);
    ResetCbzBitmapCache(&cbz_state->current_preview);
    ResetCbzBitmapCache(&cbz_state->current_interactive);
    ResetCbzAdjacentSlot(&cbz_state->prev_slot);
  ResetCbzAdjacentSlot(&cbz_state->second_prev);
    ResetCbzAdjacentSlot(&cbz_state->next_slot);
  cbz_state->recent14.clear();cbz_state->future.clear();cbz_state->attempted.clear();cbz_state->requested=-1;
    cbz_state->gpu_draw_failed = false;
    cbz_state->target_top_width = top_dims.width;
    cbz_state->target_top_height = top_dims.height;
    cbz_state->target_bottom_width = bottom_dims.width;
    cbz_state->target_bottom_height = bottom_dims.height;
    if(!retain)InitCbzWorker(cbz_state);
  }

  // The initial landscape/portrait target change above intentionally resets
  // the viewport to fit. Apply a per-manga initial zoom only AFTER that reset
  // and only on the actual first reader draw (never in background parsing).
  auto &workOptions=manga_reader::options();
  if(!cbz_state->djvu && workOptions.workZoom>=0){
    const int requested=workOptions.workZoom;workOptions.workZoom=-1;
    const bool paired=workOptions.book_view&&!orientation_utils::IsLandscape(GetOrientation());
    // Book View has no zoom control and always displays complete page pairs.
    cbz_state->viewport.zoom_index=paired?pdf_view_utils::DefaultZoomIndex():std::min(cbz_state->viewport.max_zoom_index,std::max(2,requested));
    ResetCbzViewport();
    audit19::readerLog("work_zoom_applied",GetPosition(),"requested=%d zoom=%d",requested,cbz_state->viewport.zoom_index);
  }

  if(m3::passage15().restoreZoom>=0 && GetFileName() && m3::shown12().file==GetFileName()){
    cbz_state->viewport.zoom_index=std::min(m3::passage15().restoreZoom,cbz_state->viewport.max_zoom_index);
    m3::passage15().restoreZoom=-1;
  }
  const int page_index = ClampCbzPageIndex(GetPosition(), cbz_state->page_count);
  SetPosition(page_index);
  const bool landscape_now = orientation_utils::IsLandscape(GetOrientation());
  const bool book_view_mode =
      manga_reader::options().book_view && !landscape_now;
  const bool dual_mode = manga_reader::options().dual_screen &&
                         !manga_reader::options().book_view &&
                         !cbz_state->djvu && landscape_now;
  cbz_state->offline_cache_mode = book_view_mode || dual_mode;
  // Reset cached pages whenever Dual Screen turns on or off so stale
  // single-screen or virtual-canvas bitmaps are never reused with the wrong
  // geometry. The current page and progress stay untouched.
  if (dual_mode != cbz_state->dual_screen_active) {
    cbz_state->dual_screen_active = dual_mode;
    cbz_state->opening15 = false;
    // Do not retain a GPU-only source / single-screen sample density when
    // crossing the virtual-canvas mode boundary. Progress is untouched.
    ResetCbzPageBitmap(&cbz_state->current_source);
    ResetCbzBitmapCache(&cbz_state->current_preview);
    ResetCbzBitmapCache(&cbz_state->current_interactive);
    ResetCbzAdjacentSlot(&cbz_state->prev_slot);
    ResetCbzAdjacentSlot(&cbz_state->second_prev);
    ResetCbzAdjacentSlot(&cbz_state->next_slot);
    cbz_state->recent14.clear();
    cbz_state->future.clear();
    cbz_state->attempted.clear();
    cbz_state->requested = -1;
    cbz_state->preload_pending = false;
    cbz_state->dual_logged_page = -1;
    cbz_state->dual_logged_ready = false;
    cbz_state->dual_logged_bitmap=-1;cbz_state->dual_logged_w=cbz_state->dual_logged_h=0;
    cbz_state->dual_wait_page = -1;
    cbz_state->dual_wait_ms = 0;
    cbz_state->promote_hit = -1;
    cbz_state->zoom_request_ms = 0;
    cbz_state->bookview_draw.Reset();
    cbz_state->dual_draw.Reset();
    cbz_state->bookview_draws = 0;
    cbz_state->dual_draws = 0;
  }
  // R09-BOOKVIEW: experimental dual-screen pair. Landscape falls back to the
  // regular single-page view if the flag and the geometry disagree.
  if (book_view_mode) {
    DrawCbzBookView(this, ts, cbz_state, page_index);
    return;
  }
  if (dual_mode) {
    DrawCbzDualScreen(this, ts, cbz_state, page_index);
    return;
  }
  if(cbz_state->opening15 && cbz_state->worker && manga_online::IsVirtual(cbz_state->archive_path)){
    if(cbz_state->start15<0)cbz_state->start15=page_index;
    if(cbz_state->start15!=page_index)cbz_state->opening15=false;
  }
  if(cbz_state->draw_target13!=page_index){
    cbz_state->draw_target13=page_index;cbz_state->draw_pending13=true;
    audit19::readerLog("work_zoom_draw",page_index,"zoom=%d rtl=%d",cbz_state->viewport.zoom_index,manga_reader::options().rtl()?1:0);
    TraceCbzDraw13(page_index,false);
  }
  fixed_perf::BeginView(&cbz_state->entries, "CBZ", GetFileName(), page_index,
                       cbz_state->viewport.zoom_index,
                       cbz_state->target_top_width, cbz_state->target_top_height);

  RetainCbzPrevious(cbz_state,page_index);
  if (cbz_state->current_preview.page != page_index)
    ResetCbzBitmapCache(&cbz_state->current_preview);
  if (cbz_state->current_interactive.page != page_index)
    ResetCbzBitmapCache(&cbz_state->current_interactive);

  if (!CbzPreviewCacheValid(cbz_state->current_preview, page_index))
    cbz_state->preview_panel.valid = false;
  if (!EnsureCbzPreviewCache(cbz_state, page_index, ts)) {
    cbz_state->preview_panel.valid = false;
    if(cbz_state->requested==page_index){
      // Submit now, before returning to the menu loop and SD bookkeeping.
      if(cbz_state->worker && !cbz_state->worker->job_submitted &&
         manga_online::IsVirtual(cbz_state->archive_path))
        PumpCbzPreloadWorker(cbz_state,page_index);
      char message[64];
      snprintf(message,sizeof(message),m3::readercopy::Current(true,"Loading page %d / %d..."),page_index+1,(int)cbz_state->page_count);
      // The lower screen's previous-page preview is stale until this page is
      // decoded. Blank it in the same dark palette; ready draws restore it.
      DrawCbzWaitingScreens(ts, cbz_state, true, true, message, nullptr);
      return;
    }
    IStatusReporter *reporter = GetStatusReporter();
    if (reporter && cbz_state->failed_page == page_index &&
        cbz_state->logged_failed_page != page_index) {
      DBG_LOGF_CAT(reporter, DBG_LEVEL_WARN, DBG_CAT_RENDER,
                   "CBZ page load failed page=%d path=%s entry=%s reason=%s",
                   page_index, cbz_state->archive_path.c_str(),
                   cbz_state->entries[(size_t)page_index].normalized_path.c_str(),
                   cbz_state->last_error.c_str());
      cbz_state->logged_failed_page = page_index;
    }
    if (reporter) {
      DBG_LOGF(reporter, "CBZ load failed: showing fallback page=%d reason=%s",
               page_index, cbz_state->last_error.c_str());
    }
    DrawCbzLoadFailure(this, ts, page_index, cbz_state->last_error,
                       cbz_state->djvu != NULL);
    // The permanent local error card is a presented navigation position,
    // not a successfully rendered image. This lets L/R cross a damaged
    // chapter endpoint without overwriting the last valid saved page.
    if (cbz_state->failed_page == page_index &&
        cbz_state->permanent_failed_page == page_index) {
      m3::passage15().zoom = cbz_state->viewport.zoom_index;
      m3::shown12().shown(GetFileName(), page_index, cbz_state->page_count, false);
    }
    return;
  }

  if(cbz_state->opening15 && cbz_state->start15==page_index && cbz_state->worker){
    int n=OpeningCount15(*cbz_state,page_index);
    if(n>0&&m3::passage15().fast16)cbz_state->opening15=false;
    if(OpeningWait15(*cbz_state,page_index,n,osGetTime())){
      cbz_state->ready15=n;
      char message[64];snprintf(message,sizeof(message),m3::readercopy::Current(true,"Preparing pages %d / %d"),n,std::min(3,(int)cbz_state->page_count-page_index));
      DrawCbzWaitingScreens(ts, cbz_state, true, true, message, nullptr);
      return;
    }
  }
  // The synchronous source includes an accepted lower-resolution memory
  // fallback. Let the GPU scale it without a second full bitmap allocation.
  bool use_source = (debug_runtime::ForceSynchronousCbzDecode() && !(cbz_state->worker && manga_online::IsVirtual(cbz_state->archive_path))) &&
      CbzSourceRenderable(cbz_state->current_source, page_index,
                     cbz_state->viewport.zoom_index,
                     cbz_state->target_top_width,
                     cbz_state->target_top_height);
  if ((debug_runtime::ForceSynchronousCbzDecode() && !(cbz_state->worker && manga_online::IsVirtual(cbz_state->archive_path))) && !use_source &&
      !CbzBitmapCacheValid(cbz_state->current_interactive, page_index,
                           cbz_state->viewport.zoom_index)) {
    EnsureCbzInteractiveCache(cbz_state, page_index, ts);
    use_source = CbzSourceRenderable(cbz_state->current_source, page_index,
                                cbz_state->viewport.zoom_index,
                                cbz_state->target_top_width,
                                cbz_state->target_top_height);
  }

  const pdf_view_utils::NormalizedRect viewport =
      ComputeCurrentCbzViewport(cbz_state);
  cbz_state->viewport.center_x = viewport.left + viewport.width * 0.5f;
  cbz_state->viewport.center_y = viewport.top + viewport.height * 0.5f;
  // While a denser zoom is in flight, show the existing same-page bitmap.
  // Leave the scheduler's strict zoom match untouched.
  const bool has_interactive = CbzBitmapCacheValid(
      cbz_state->current_interactive, page_index, cbz_state->viewport.zoom_index) ||
      (cbz_state->worker && manga_online::IsVirtual(cbz_state->archive_path) &&
       CbzPreviewCacheValid(cbz_state->current_interactive,page_index));
  // Keep the same sampling phase during cached pans and on release.
  const bool high_quality_viewport = !cbz_state->viewport.interaction_active ||
      (has_interactive && cbz_state->is_new_3ds);
  const pdf_view_utils::PreviewLayout preview_layout =
      pdf_view_utils::ComputePreviewLayoutInBounds(
          cbz_state->page_width, cbz_state->page_height,
          fixed_layout_preview::kPadding, fixed_layout_preview::kPadding,
          cbz_state->target_bottom_width -
              2 * fixed_layout_preview::kPadding,
          cbz_state->target_bottom_height -
              2 * fixed_layout_preview::kPadding);

  ScopedTextRenderState saved_state(ts);
  ts->SetStyle(TEXT_STYLE_BROWSER);
  ts->margin.bottom = 0;

  bool gpu_drawn = false;
  auto &engine=manga_reader::options();
  engine.streamQueued=false;
  // Promotion resets current_source and increments generation. Online pages
  // have no synchronous source, so its texture slot is available for panning.
  const bool online05=manga_online::IsVirtual(cbz_state->archive_path);
  // Synchronous devices retain the decoded CPU raster; workers retain the
  // interactive cache. Neither path discards pixels on a GPU failure.
  if (online05 && engine.streamGpu() && (use_source || (has_interactive && cbz_state->worker))) {
    auto &source=cbz_state->current_source;
    auto &cache=cbz_state->current_interactive;
    const bool resident=source.gpu.Matches(source.generation);
    if(resident || cbz_state->viewport.interaction_active){
      const u64 start=resident?0:osGetTime();
      const int w=use_source?source.bitmap.width:cache.bitmap_width;
      const int h=use_source?source.bitmap.height:cache.bitmap_height;
      gpu_drawn=QueueStream04(ts,source.gpu,source.generation,
          use_source?source.bitmap.pixels:cache.pixels,w,h,viewport,
          cbz_state->target_top_width,cbz_state->target_top_height,engine.textureBudget());
      if(!resident) audit19::readerLog("r05_upload",page_index,"ok=%d ms=%llu w=%d h=%d",
        (int)gpu_drawn,(unsigned long long)(osGetTime()-start),w,h);
      engine.streamQueued=gpu_drawn;
      if(!gpu_drawn){
        source.gpu.Reset();
        engine.gpuFault=true;
        fixed_layout_gpu::Software(ts,true);
      }
    }
  }
  if (!online05 && use_source && !cbz_state->gpu_draw_failed) {
    Book::CbzState::PageBitmap &source = cbz_state->current_source;
    if (source.gpu.Upload(ts, source.bitmap.pixels.data(),
                          source.bitmap.pixels.size(), source.bitmap.width,
                          source.bitmap.height, source.bitmap.width,
                          source.generation)) {
      const auto layout = pdf_view_utils::ComputePreviewLayout(
          std::max(1, (int)(viewport.width * source.bitmap.width + 0.5f)),
          std::max(1, (int)(viewport.height * source.bitmap.height + 0.5f)),
          cbz_state->target_top_width, cbz_state->target_top_height);
      gpu_drawn = fixed_layout_gpu::Queue(
          ts, source.gpu, {0, 0, 1, 1},
          {viewport.left, viewport.top, viewport.width, viewport.height},
          {(float)layout.x, (float)layout.y, (float)layout.width,
           (float)layout.height});
      if (gpu_drawn)
        std::vector<u16>().swap(source.bitmap.pixels);
      else {
        source.gpu.Reset();
        if (source.bitmap.pixels.empty())
          use_source = EnsureCbzSourceLoaded(cbz_state, page_index,
                                             cbz_state->viewport.zoom_index);
        // Reconstruction above starts a new source; keep this failed request
        // on CPU until navigation or a real source/configuration change.
        cbz_state->gpu_draw_failed = true;
      }
    }
  }
  if (!gpu_drawn) {
    ts->SetScreen(ts->screenleft);
    ts->ClearScreen();
    if (use_source) {
      const CbzBitmap &source = cbz_state->current_source.bitmap;
      BlitCbzViewport(ts, ts->screenleft, cbz_state->target_top_height,
                      cbz_state->target_top_width, cbz_state->target_top_height,
                      source.pixels, source.width, source.height, viewport,
                      high_quality_viewport);
    } else if (has_interactive) {
      BlitCbzCacheViewport(
          ts, ts->screenleft, cbz_state->target_top_height,
          cbz_state->target_top_width, cbz_state->target_top_height,
          cbz_state->current_interactive, viewport, high_quality_viewport);
    } else {
      BlitCbzCacheViewport(
          ts, ts->screenleft, cbz_state->target_top_height,
          cbz_state->target_top_width, cbz_state->target_top_height,
          cbz_state->current_preview, viewport, high_quality_viewport);
    }
  }
  DrawCbzPreviewPanel(this, ts, cbz_state, page_index, preview_layout,
                      viewport);
  if(cbz_state->draw_target13==page_index && cbz_state->draw_pending13){
    const auto &src=cbz_state->current_source.bitmap;
    const auto &cache=cbz_state->current_interactive;
    audit19::readerLog("r05_draw",page_index,"original=%dx%d source=%dx%d cache=%dx%d output=%dx240 orientation=%d zoom=%d gpu=%d model=%d profile=%d sharp=%d",
        (int)cbz_state->page_width,(int)cbz_state->page_height,src.width,src.height,
        cache.bitmap_width,cache.bitmap_height,wide?800:400,(int)GetOrientation(),cbz_state->viewport.zoom_index,(int)gpu_drawn,
        manga_reader::options().model,manga_reader::options().profile,manga_reader::options().strength());
    audit19::memory("r05_draw",page_index);
    TraceCbzDraw13(page_index,true);cbz_state->draw_pending13=false;
  }
  if(measure_pan){
    engine.panStart=pan_start;
    engine.panGpu=gpu_drawn;

  }
  m3::passage15().zoom=cbz_state->viewport.zoom_index;
  m3::shown12().shown(GetFileName(),page_index,cbz_state->page_count);
  fixed_perf::Drawn(use_source || has_interactive ? 2 : 1);
}

void Book::SetCbzViewportInteraction(bool active) {
  if (!IsCbz() || !cbz_state)
    return;
  cbz_state->viewport.interaction_active = active;
}

void Book::ResetCbzViewport() {
  if (!IsCbz() || !cbz_state)
    return;
  const fixed_layout_viewport_utils::PageTurnDirection direction =
      (cbz_state->djvu ? (GetPrefs() && GetPrefs()->fixed_layout_rtl) : manga_reader::options().rtl())
          ? fixed_layout_viewport_utils::PAGE_TURN_RIGHT_TO_LEFT
          : fixed_layout_viewport_utils::PAGE_TURN_LEFT_TO_RIGHT;
  const fixed_layout_viewport_utils::ViewportCenter center =
      fixed_layout_viewport_utils::DefaultPageTurnViewportCenter(direction);
  cbz_state->viewport.center_x = center.x;
  cbz_state->viewport.center_y = center.y;
  cbz_state->viewport.interaction_active = false;
}

bool Book::ChangeCbzZoom(int delta) {
  if (!IsCbz() || !cbz_state || delta == 0)
    return false;

  const int next = std::min(
      cbz_state->viewport.max_zoom_index,
      pdf_view_utils::ClampInteractiveZoomIndexForDevice(
          cbz_state->viewport.zoom_index + delta, cbz_state->is_new_3ds));
  if (next == cbz_state->viewport.zoom_index)
    return false;

  cbz_state->opening15=false;
  const int old=cbz_state->viewport.zoom_index;
  cbz_state->current_source.retained_zoom_index = -1;
  cbz_state->viewport.zoom_index = next;
  if (audit19::logging23())
    cbz_state->zoom_request_ms = osGetTime();
  if (ReuseCbzSamples(*cbz_state,old,next)) {
    audit19::readerLog("r05_zoom_reuse",GetPosition(),"from=%d to=%d",old,next);
    return true;
  }
  const bool keep=cbz_state->worker && manga_online::IsVirtual(cbz_state->archive_path) &&
      CbzPreviewCacheValid(cbz_state->current_interactive,GetPosition());
  if(!keep) ResetCbzBitmapCache(&cbz_state->current_interactive);
  ResetCbzAdjacentSlot(&cbz_state->prev_slot);
  ResetCbzAdjacentSlot(&cbz_state->second_prev);
  ResetCbzAdjacentSlot(&cbz_state->next_slot);
  cbz_state->recent14.clear();cbz_state->future.clear();cbz_state->attempted.clear();cbz_state->requested=-1;
  cbz_state->preload_pending = false;
  return true;
}

bool Book::MoveCbzViewportToPreview(int touch_x, int touch_y) {
  if (!IsCbz() || !cbz_state)
    return false;

  const pdf_view_utils::PreviewLayout preview =
      pdf_view_utils::ComputePreviewLayoutInBounds(
          cbz_state->page_width, cbz_state->page_height,
          fixed_layout_preview::kPadding, fixed_layout_preview::kPadding,
          cbz_state->target_bottom_width -
              2 * fixed_layout_preview::kPadding,
          cbz_state->target_bottom_height -
              2 * fixed_layout_preview::kPadding);
  const pdf_view_utils::NormalizedRect viewport =
      ComputeCurrentCbzViewport(cbz_state);
  const pdf_view_utils::NormalizedPoint center =
      pdf_view_utils::RecenterViewportFromPreview(preview, viewport, touch_x,
                                                  touch_y);
  const float dx = std::abs(center.x - cbz_state->viewport.center_x);
  const float dy = std::abs(center.y - cbz_state->viewport.center_y);
  if (dx < 0.0005f && dy < 0.0005f)
    return false;

  cbz_state->viewport.center_x = center.x;
  cbz_state->viewport.center_y = center.y;
  return true;
}

static bool PanCbzScreen(Book::CbzState *cbz_state,float dx,float dy){
  const auto rect=ComputeCurrentCbzViewport(cbz_state);
  // Move in fractions of the visible screen. At high zoom a stick motion
  // should not travel several screens. Clamp before scheduling a redraw.
  const float new_x=std::max(rect.width*0.5f,std::min(1.0f-rect.width*0.5f,
      cbz_state->viewport.center_x+dx*rect.width*0.70f));
  const float new_y=std::max(rect.height*0.5f,std::min(1.0f-rect.height*0.5f,
      cbz_state->viewport.center_y+dy*rect.height*0.70f));
  if (std::abs(new_x - cbz_state->viewport.center_x) < 0.0005f &&
      std::abs(new_y - cbz_state->viewport.center_y) < 0.0005f)
    return false;
  cbz_state->viewport.center_x = new_x;
  cbz_state->viewport.center_y = new_y;
  return true;
}

bool Book::TranslateCbzViewport(float dx, float dy) {
  if (!IsCbz() || !cbz_state)
    return false;
  return PanCbzScreen(cbz_state,dx,dy);
}

// R09-FINAL: direct touch pan in Dual Screen (no preview-panel mapping).
// dx/dy are touch deltas in physical logical pixels; dragging moves the page
// with the finger.
bool Book::PanCbzViewportByPixels(float dx_pixels, float dy_pixels) {
  if (!IsCbz() || !cbz_state)
    return false;
  const auto rect = ComputeCurrentCbzViewport(cbz_state);
  if (rect.width >= 0.999f && rect.height >= 0.999f)
    return false;
  float view_w = (float)cbz_state->target_top_width;
  float view_h = (float)cbz_state->target_top_height;
  if (cbz_state->dual_screen_active) {
    const auto g = dual_screen_utils::ComputeGeometry(
        cbz_state->target_top_width, cbz_state->target_top_height,
        cbz_state->target_bottom_width, cbz_state->target_bottom_height);
    view_w = (float)g.virtual_w;
    view_h = (float)g.virtual_h;
  }
  const float pw = std::max(1.0f, cbz_state->page_width);
  const float ph = std::max(1.0f, cbz_state->page_height);
  const float fit = std::min(view_w / pw, view_h / ph);
  const float zoom =
      pdf_view_utils::MangaZoomForIndex(cbz_state->viewport.zoom_index);
  const float display_w = std::max(1.0f, pw * fit * zoom);
  const float display_h = std::max(1.0f, ph * fit * zoom);
  const float new_x = std::max(
      rect.width * 0.5f,
      std::min(1.0f - rect.width * 0.5f,
               cbz_state->viewport.center_x - dx_pixels / display_w));
  const float new_y = std::max(
      rect.height * 0.5f,
      std::min(1.0f - rect.height * 0.5f,
               cbz_state->viewport.center_y - dy_pixels / display_h));
  if (std::abs(new_x - cbz_state->viewport.center_x) < 0.0005f &&
      std::abs(new_y - cbz_state->viewport.center_y) < 0.0005f)
    return false;
  cbz_state->viewport.center_x = new_x;
  cbz_state->viewport.center_y = new_y;
  return true;
}

bool Book::JumpCbzChapter(int delta) {
  (void)delta;
  return false;
}

bool Book::HasPendingCbzDeferredWork() const {
  if (!IsCbz() || !cbz_state || cbz_state->page_count == 0)
    return false;
  const bool online_worker =
      cbz_state->worker && manga_online::IsVirtual(cbz_state->archive_path);
  const bool offline_prefetch_mode =
      cbz_state->offline_cache_mode && !cbz_state->worker &&
      !cbz_state->djvu && !manga_online::IsVirtual(cbz_state->archive_path);
  if (debug_runtime::ForceSynchronousCbzDecode() && !online_worker &&
      !offline_prefetch_mode)
    return false;

  const int page_index = ClampCbzPageIndex(position, cbz_state->page_count);
  if (cbz_state->failed_page == page_index)
    return false;
  const bool book_view_mode = manga_reader::options().book_view &&
      !orientation_utils::IsLandscape(GetOrientation());
  const bool dual_offline =
      offline_prefetch_mode && cbz_state->dual_screen_active;
  if (!CbzPreviewCacheValid(cbz_state->current_preview, page_index) &&
      !(dual_offline && CbzOfflinePageResident(cbz_state, page_index)))
    return true;
  // R09D-BOOKVIEW: the pair is complete once the partner page is resident.
  // The current page keeps its preview cache; its interactive cache is not
  // part of Book View, so it must not keep the deferred pump awake.
  if (book_view_mode) {
    const bool partner_pending =
        book_view_utils::HasPairPartner(page_index,
                                        (int)cbz_state->page_count) &&
        !CbzBookViewPartnerResident(cbz_state, page_index + 1);
    if (partner_pending)
      return true;
    // R09-OPT-FINAL: offline idle prefetch of the next pair.
    if (offline_prefetch_mode)
      return OfflineBookViewPrefetchTarget(cbz_state, page_index) >= 0;
    return false;
  }
  if (dual_offline) {
    if (!CbzOfflinePageResident(cbz_state, page_index))
      return true;
    return OfflineDualPrefetchTarget(cbz_state, page_index) >= 0;
  }
  if (!CbzBitmapCacheValid(cbz_state->current_interactive, page_index,
                           cbz_state->viewport.zoom_index)) {
    return true;
  }
  switch (GetCbzWorkerQueueState(cbz_state)) {
    case CBZ_WORKER_READY_TO_INTEGRATE:
      return true;
    case CBZ_WORKER_PENDING:
      return manga_online::IsVirtual(cbz_state->archive_path);
    case CBZ_WORKER_IDLE:
      break;
  }
  if(cbz_state->worker && manga_online::IsVirtual(cbz_state->archive_path)) return true;
  if(cbz_state->worker && cbz_state->worker->failed_anchor==page_index) return false;
  return HasCbzNeighborPending(cbz_state, page_index);
}

u32 Book::GetCbzDeferredDelayMs() const {
  if (!IsCbz() || !cbz_state || cbz_state->page_count == 0)
    return 0;
  const bool online_worker =
      cbz_state->worker && manga_online::IsVirtual(cbz_state->archive_path);
  const bool offline_prefetch_mode =
      cbz_state->offline_cache_mode && !cbz_state->worker &&
      !cbz_state->djvu && !manga_online::IsVirtual(cbz_state->archive_path);
  if (debug_runtime::ForceSynchronousCbzDecode() && !online_worker &&
      !offline_prefetch_mode)
    return 0;

  const int page_index = ClampCbzPageIndex(position, cbz_state->page_count);
  const bool book_view_mode = manga_reader::options().book_view &&
      !orientation_utils::IsLandscape(GetOrientation());
  if (book_view_mode) {
    // R09D-BOOKVIEW: only poll while the pair partner is still missing.
    if (!CbzPreviewCacheValid(cbz_state->current_preview, page_index) ||
        (book_view_utils::HasPairPartner(page_index,
                                         (int)cbz_state->page_count) &&
         !CbzBookViewPartnerResident(cbz_state, page_index + 1)))
      return kCbzPreloadDeferredDelayMs;
    if (offline_prefetch_mode)
      return OfflineBookViewPrefetchTarget(cbz_state, page_index) >= 0
                 ? kCbzPreloadDeferredDelayMs : 0;
    return 0;
  }
  if (offline_prefetch_mode && cbz_state->dual_screen_active) {
    if (!CbzOfflinePageResident(cbz_state, page_index))
      return 16;
    return OfflineDualPrefetchTarget(cbz_state, page_index) >= 0 ? 16 : 0;
  }
  if (!CbzPreviewCacheValid(cbz_state->current_preview, page_index) ||
      !CbzBitmapCacheValid(cbz_state->current_interactive, page_index,
                           cbz_state->viewport.zoom_index)) {
    return cbz_state->dual_screen_active ? 16 : kCbzInteractiveDeferredDelayMs;
  }
  switch (GetCbzWorkerQueueState(cbz_state)) {
    case CBZ_WORKER_READY_TO_INTEGRATE:
    case CBZ_WORKER_PENDING:
      return 16;
    case CBZ_WORKER_IDLE:
      break;
  }
  return HasCbzNeighborPending(cbz_state, page_index)
             ? kCbzPreloadDeferredDelayMs
             : 0;
}

bool Book::PumpDeferredCbzWork(u32 budget_ms) {
  (void)budget_ms;
  if (!IsCbz() || !cbz_state || cbz_state->page_count == 0)
    return false;
  const bool online_worker =
      cbz_state->worker && manga_online::IsVirtual(cbz_state->archive_path);
  const bool offline_prefetch_mode =
      cbz_state->offline_cache_mode && !cbz_state->worker &&
      !cbz_state->djvu && !manga_online::IsVirtual(cbz_state->archive_path);
  if (debug_runtime::ForceSynchronousCbzDecode() && !online_worker &&
      !offline_prefetch_mode)
    return false;

  const int page_index = ClampCbzPageIndex(position, cbz_state->page_count);
  const bool book_view_mode = manga_reader::options().book_view &&
      !orientation_utils::IsLandscape(GetOrientation());
  if (offline_prefetch_mode &&
      (book_view_mode || cbz_state->dual_screen_active)) {
    // R09-OPT-FINAL: offline Book View / Dual Screen idle prefetch. One page
    // per call; speculative work never forces a visible redraw.
    return PumpOfflinePrefetch(cbz_state, page_index, book_view_mode,
                               cbz_state->dual_screen_active);
  }
  if(cbz_state->worker && manga_online::IsVirtual(cbz_state->archive_path)){
    // R09D-BOOKVIEW: the bottom screen waits for the pair partner at
    // page_index + 1. The worker publishes it into next_slot, so watch that
    // slot directly and report the arrival as work. Without this the main
    // loop sees "nothing done" and never redraws the second screen.
    const bool book_view = manga_reader::options().book_view &&
                           !orientation_utils::IsLandscape(GetOrientation());
    const int partner = book_view ? page_index + 1 : -1;
    const bool partner_in_range =
        partner >= 0 && partner < (int)cbz_state->page_count;
    const bool partner_before =
        partner_in_range && CbzBookViewPartnerResident(cbz_state, partner);
    const bool promoted = PromoteCbzAdjacentSlotIfMatching(cbz_state,page_index);
    if(book_view){
      // Never force the current page in Book View: that result is integrated
      // into next_slot and would evict the resident pair partner.
      cbz_state->requested=-1;
    }else if(cbz_state->failed_page!=page_index && !CbzBitmapCacheValid(cbz_state->current_interactive,page_index,cbz_state->viewport.zoom_index)) cbz_state->requested=page_index;
    else cbz_state->requested=-1;
    const int failed_before=cbz_state->failed_page;
    PumpCbzPreloadWorker(cbz_state,page_index);
    const bool partner_arrived = partner_in_range && !partner_before &&
        CbzBookViewPartnerResident(cbz_state, partner);
    if(partner_arrived)
      audit19::readerLog("r09_bookview_ready", partner,
                         "pair=%d wait_ms=%llu", page_index,
                         (unsigned long long)(cbz_state->bookview_wait_ms &&
                             cbz_state->bookview_wait_page==partner
                                 ? osGetTime()-cbz_state->bookview_wait_ms
                                 : 0));
    const bool ready = PromoteCbzAdjacentSlotIfMatching(cbz_state,page_index);
    if(cbz_state->opening15 && cbz_state->start15==page_index){
      int n=OpeningCount15(*cbz_state,page_index);
      if(n>0&&m3::passage15().fast16)cbz_state->opening15=false;
      if(!OpeningWait15(*cbz_state,page_index,n,osGetTime())||n!=cbz_state->ready15){
        if(!cbz_state->opening15&&n>0)TraceOpening15(page_index,n);
        cbz_state->ready15=n;return true;
      }
    }
    return promoted || ready || partner_arrived ||
           (failed_before!=page_index && cbz_state->failed_page==page_index);
  }
  const u64 start_ms = osGetTime();
  bool worked = false;

  if (!CbzPreviewCacheValid(cbz_state->current_preview, page_index)) {
    const bool preview_worked = EnsureCbzPreviewCache(cbz_state, page_index);
    worked = preview_worked || worked;
    if (budget_ms > 0 && osGetTime() - start_ms >= budget_ms)
      return worked;
  }

  if (!CbzBitmapCacheValid(cbz_state->current_interactive, page_index,
                           cbz_state->viewport.zoom_index)) {
    if (EnsureCbzInteractiveCache(cbz_state, page_index))
      worked = true;
    if (budget_ms > 0 && osGetTime() - start_ms >= budget_ms)
      return worked;
  }

  const CbzPreloadPumpResult preload_result =
      PumpCbzPreloadWorker(cbz_state, page_index);
  return worked || preload_result == CbzPreloadPumpResult::Integrated;
}

void Book::CancelCbzDeferredWork() {
  if (!IsCbz() || !cbz_state)
    return;
  cbz_state->preload_pending = false;
}
