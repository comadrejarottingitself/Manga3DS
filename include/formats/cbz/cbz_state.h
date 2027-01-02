#pragma once
#include "manga_reader_options.h"
#include "formats/cbz/manga_detail.h"

#include "book/book.h"
#include "formats/common/fixed_layout_bitmap_cache.h"
#include "formats/common/fixed_layout_gpu_renderer.h"
#include "formats/common/fixed_layout_preview_panel.h"
#include "formats/common/fixed_layout_viewport_utils.h"
#include "formats/cbz/cbz_types.h"
#include "formats/cbz/cbz_archive.h"
#include "formats/cbz/cbz_decode.h"
#include "formats/common/pdf_view_utils.h"
#include "shared/dual_screen_utils.h"
#include "shared/frame_stats.h"
#include <cmath>

#include <3ds.h>

#include <string>
#include <vector>
#include <list>
#include <set>
#include <atomic>

class DjvuDocument;
namespace manga_online { struct Connection; }

struct Book::CbzState {
  struct BitmapCache : fixed_layout_bitmap_cache::Base {
    BitmapCache() : Base() {}
  };

  struct PageBitmap {
    int page;
    int zoom_index;
    int requested_zoom_index;
    // A failed denser zoom may use the last valid same-page samples until
    // the reader explicitly changes zoom again.
    int retained_zoom_index;
    int original_width;
    int original_height;
    CbzBitmap bitmap;
    uint64_t generation;
    fixed_layout_gpu::TextureCache gpu;

    PageBitmap()
        : page(-1), zoom_index(-1), requested_zoom_index(-1), retained_zoom_index(-1), original_width(0),
          original_height(0), bitmap(), generation(0), gpu() {}
  };

  struct AdjacentSlot {
    int page;
    int zoom_index;
    float page_width;
    float page_height;
    BitmapCache preview;
    BitmapCache interactive;

    AdjacentSlot()
        : page(-1), zoom_index(-1), page_width(0.0f), page_height(0.0f),
          preview(), interactive() {}
  };

  struct CbzWorker {
    volatile bool shutdown_requested;
    std::atomic<bool> cancel{false};
    volatile bool job_pending;
    bool job_submitted;
    int job_page_index;
    int job_zoom_index;
    std::string job_archive_path;
    CbzPageEntry job_entry;
    bool job_wide = false;
    int sample_floor=2, sharp=0;
    bool job_result;
    std::atomic<bool> received17{false};
    u64 read17=0,decode17=0,scale17=0;
    u64 grace_until=0;
    bool compressed_only = false;
    struct Ahead13 {
      Thread thread=nullptr;
      LightEvent wake;
      std::atomic<bool> stop{false},cancel{false},busy{false};
      CbzPageEntry entry;
      int page=-1, last=-1, anchor=-1;
      bool ok=false;
    } ahead;
    int failed_anchor = -1, failed_target = -1;
    int job_max_zoom=0, job_tw=0, job_th=0, job_bw=0, job_bh=0;
    int prefetch_anchor = -1;
    int prefetch_offset = 2;
    AdjacentSlot result_slot;
    LightEvent submit_event;
    LightEvent done_event;
    Thread thread_handle;

    CbzWorker()
        : shutdown_requested(false), job_pending(false), job_submitted(false),
          job_page_index(-1), job_zoom_index(-1), job_archive_path(),
          job_entry(), job_result(false), result_slot(),
          thread_handle(NULL) {}
  };

  // Main-thread reader; background/cover reads keep their own handles.
  CbzArchiveReader archive_reader;
  // Lazily allocated only by the synchronous online path. ResetCbzState
  // closes this chapter-owned transport; worker transports stay separate.
  manga_online::Connection *sync_online_connection = nullptr;
  // Set for DjVu books, which reuse this viewer: pages then come from the
  // document instead of archive entries (entries only carry the page count).
  DjvuDocument *djvu;
  fz_context *decode_context;
  std::string archive_path;
  int target_top_width;
  int target_top_height;
  int target_bottom_width;
  int target_bottom_height;
  std::vector<CbzPageEntry> entries;
  u16 page_count;
  bool is_new_3ds;
  fixed_layout_viewport_utils::ViewportState viewport;
  float page_width;
  float page_height;
  PageBitmap current_source;
  BitmapCache current_preview;
  fixed_layout_preview_panel::State preview_panel;
  BitmapCache current_interactive;
  AdjacentSlot prev_slot;
  AdjacentSlot second_prev;
  AdjacentSlot next_slot;
  std::list<AdjacentSlot> future;
  // Displayed pairs are distinct from speculative pages. Most recent first.
  std::list<AdjacentSlot> recent14;
  bool hasRecent14(int page) const {
    for(const auto &item:recent14)
      if(item.page==page && item.zoom_index==viewport.zoom_index)return true;
    return false;
  }
  std::set<int> attempted;
  int anchor = -1;
  u64 turn14=0;
  int window14=3;
  int requested = -1;
  int start15=-1,ready15=-1;
  bool opening15=true;
  u64 firstReady15=0;
  int draw_target13=-1;
  bool draw_pending13=false;
  // Render-only: suppress theme-coloured HUD rectangles over a waiting frame.
  bool loading_placeholder=false;
  CbzWorker *worker;
  bool worker_init_attempted;
  bool preload_pending;
  int failed_page;
  int permanent_failed_page; // exact local entry, not network/heap failure
  int logged_failed_page;
  std::string last_error;
  bool gpu_draw_failed = false;
  bool wide_top_screen = false;
  // R09-BOOKVIEW: last pair actually presented, for logging and diagnostics.
  int bookview_first = -1;
  int bookview_second = -1;
  bool bookview_second_ready = false;
  // R09D-BOOKVIEW: pair page that is still waiting for its partner, and when
  // the wait started. Used only for diagnostics (arrival latency).
  int bookview_wait_page = -1;
  u64 bookview_wait_ms = 0;
  // R09-FINAL: Dual Screen state (one page across both screens, landscape).
  bool dual_screen_active = false;
  int dual_logged_page = -1;
  int dual_logged_zoom = -1;
  bool dual_logged_ready = false;
  int dual_logged_bitmap=-1,dual_logged_w=0,dual_logged_h=0;
  int dual_wait_page = -1;
  u64 dual_wait_ms = 0;
  // R09-OPT-FINAL: true while Book View or Dual Screen owns the caches. Used
  // to allow offline page retention and idle prefetch without touching the
  // Normal/Horizontal paths.
  bool offline_cache_mode = false;
  // R09-OPT-FINAL: where the last promoted bitmap came from (-1 none, 0
  // recent, 1 prev slot, 2 second prev, 3 next slot, 4 future slot).
  int promote_hit = -1;
  // R09-OPT-FINAL: lightweight per-mode draw-time windows (main thread only,
  // updated only when diagnostic logging is enabled).
  frame_stats::Window bookview_draw;
  frame_stats::Window dual_draw;
  uint32_t bookview_draws = 0;
  uint32_t dual_draws = 0;
  // Timestamp of the last zoom request, for zoom latency logging.
  u64 zoom_request_ms = 0;

  CbzState()
      : djvu(NULL), decode_context(NULL), archive_path(), target_top_width(240), target_top_height(400),
        target_bottom_width(240), target_bottom_height(320), entries(),
        page_count(0), is_new_3ds(false),
        viewport(), page_width(1.0f), page_height(1.0f),
        current_source(),
        current_preview(), preview_panel(), current_interactive(), prev_slot(), next_slot(),
        worker(NULL), worker_init_attempted(false), preload_pending(false),
        failed_page(-1), permanent_failed_page(-1), logged_failed_page(-1), last_error(),
        dual_screen_active(false), dual_logged_page(-1),
        dual_logged_zoom(-1), dual_logged_ready(false),
        dual_wait_page(-1), dual_wait_ms(0), offline_cache_mode(false),
        promote_hit(-1), bookview_draw(), dual_draw(), bookview_draws(0),
        dual_draws(0), zoom_request_ms(0) {}
};

inline void ResetCbzBitmapCache(Book::CbzState::BitmapCache *cache) {
  if (!cache)
    return;
  cache->page = -1;
  cache->zoom_index = -1;
  cache->bitmap_width = 0;
  cache->bitmap_height = 0;
  std::vector<u16>().swap(cache->pixels);
}

inline bool CbzBitmapCacheValid(const Book::CbzState::BitmapCache &cache,
                                int page, int zoom_index) {
  return cache.page == page && cache.zoom_index == zoom_index &&
         cache.bitmap_width > 0 && cache.bitmap_height > 0 &&
         !cache.pixels.empty();
}

inline bool CbzPreviewCacheValid(const Book::CbzState::BitmapCache &cache,
                                 int page) {
  return cache.page == page && cache.bitmap_width > 0 &&
         cache.bitmap_height > 0 && !cache.pixels.empty();
}

// R09-FINAL: decode/display target in pixels. Single-screen modes use the top
// screen size. Dual Screen uses the virtual canvas (320 x 464 with the hinge
// overlap) so one bitmap covers both screens. The 900-pixel profile cap is
// kept by scaling the base target down when the supersampled sample density
// would exceed 900 px on the longest side.
inline void CbzDecodeTarget(const Book::CbzState &s, int sample_zoom_index,
                            int *out_w, int *out_h) {
  if (!out_w || !out_h)
    return;
  if (!s.dual_screen_active) {
    *out_w = s.target_top_width;
    *out_h = s.target_top_height;
    return;
  }
  const dual_screen_utils::Geometry g = dual_screen_utils::ComputeGeometry(
      s.target_top_width, s.target_top_height, s.target_bottom_width,
      s.target_bottom_height);
  int tw = g.virtual_w;
  int th = g.virtual_h;
  const float zoom = pdf_view_utils::MangaZoomForIndex(
      sample_zoom_index < 0 ? 0 : sample_zoom_index);
  const float longest =
      std::max((float)tw, (float)th) * std::max(1.0f, zoom);
  if (longest > 900.0f) {
    const float f = 900.0f / longest;
    tw = std::max(1, (int)std::floor((float)tw * f + 0.5f));
    th = std::max(1, (int)std::floor((float)th * f + 0.5f));
  }
  *out_w = tw;
  *out_h = th;
}

inline void ResetCbzAdjacentSlot(Book::CbzState::AdjacentSlot *slot) {
  if (!slot)
    return;
  slot->page = -1;
  slot->zoom_index = -1;
  slot->page_width = 0.0f;
  slot->page_height = 0.0f;
  ResetCbzBitmapCache(&slot->preview);
  ResetCbzBitmapCache(&slot->interactive);
}

// Main thread only. Count adjacent decoded pairs, not compressed HTTP bodies.
inline int OpeningCount15(const Book::CbzState &s,int page){
 int count=0;
 const int zoom=s.viewport.zoom_index;
 for(int i=page;i<page+3&&i<s.page_count;++i){
  auto match=[&](const Book::CbzState::AdjacentSlot &v){
   return v.page==i&&CbzPreviewCacheValid(v.preview,i)&&CbzBitmapCacheValid(v.interactive,i,zoom);
  };
  bool ready=CbzPreviewCacheValid(s.current_preview,i)&&CbzBitmapCacheValid(s.current_interactive,i,zoom);
  ready=ready||match(s.next_slot);
  for(const auto &item:s.future)if(match(item)){ready=true;break;}
  if(!ready)break;
  ++count;
 }
 return count;
}
inline bool OpeningWait15(Book::CbzState &s,int page,int ready,u64 now){
 if(!s.opening15)return false;
 if(s.start15<0)s.start15=page;
 if(ready>0&&!s.firstReady15)s.firstReady15=now;
 if(page!=s.start15 || ready>0 || s.failed_page==page)
  s.opening15=false;
 return s.opening15;
}

// No pixel changes when both zoom levels use the same sampling floor.
// Never modify the active worker's job or its result while it is running.
inline bool ReuseCbzSamples(Book::CbzState &s,int old,int next){
  const int floor=manga_reader::options().floorIndex(s.wide_top_screen);
  if(s.djvu || (next>old && next>floor) || !s.worker ||
     s.current_interactive.zoom_index!=old || s.current_interactive.pixels.empty())return false;
  auto update=[&](Book::CbzState::AdjacentSlot &slot){
    if(slot.zoom_index==old && slot.interactive.zoom_index==old){
      slot.zoom_index=next;
      slot.interactive.zoom_index=next;
    }
  };
  s.current_interactive.zoom_index=next;
  update(s.prev_slot);update(s.second_prev);update(s.next_slot);
  for(auto &slot:s.future)update(slot);
  for(auto &slot:s.recent14)update(slot);
  return true;
}
