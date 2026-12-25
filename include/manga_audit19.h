// Manga3DS AUDIT20 diagnostic logging.
// Fixed buffers, batched writes and hashed URLs keep logging off the frame path
// and out of sensitive request strings. All functions are safe to call from
// the main thread or a reader worker.
#pragma once

#include <stdint.h>
#include <stddef.h>

namespace audit19 {
inline uint32_t nextTransfer(){
 static uint32_t serial=0;
 return __atomic_add_fetch(&serial,1u,__ATOMIC_RELAXED);
}
}
#ifdef __3DS__

#include <3ds.h>
#include <malloc.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <string>
#include "shared/path_constants.h"
#include "app/version.h"
#include "manga_net_metrics.h"

namespace audit19 {

enum { kOpen = 0, kHttp = 1, kCovers = 2, kMemory = 3, kLogCount = 4 };

struct State {
  char buf[kLogCount][16384];
  size_t used[kLogCount];
  volatile int lock;
  volatile int ioLock;
  uint64_t nextOpen;
  uint64_t openId;
  uint64_t openStart;
  uint64_t drawRequestedAt;
  bool drawLogged;
  const char *origin;
  uint32_t sessionId;
  uint64_t sessionStart;
  bool new3ds;
};

inline State &state() {
  static State s = {};
  return s;
}

inline void lockBuf() {
  while (__sync_lock_test_and_set(&state().lock, 1)) svcSleepThread(100000LL);
}
inline void unlockBuf() { __sync_lock_release(&state().lock); }
inline void lockIo() {
  while (__sync_lock_test_and_set(&state().ioLock, 1)) svcSleepThread(100000LL);
}
inline void unlockIo() { __sync_lock_release(&state().ioLock); }

inline const std::string &logPath(int which) {
  static const std::string paths[kLogCount] = {
      paths::GetSdmcBase() + "/r07.log",
      paths::GetSdmcBase() + "/r07_http.log",
      paths::GetSdmcBase() + "/r07_covers.log",
      paths::GetSdmcBase() + "/r07_memory.log"};
  return paths[(which >= 0 && which < kLogCount) ? which : kOpen];
}

inline void writeFlushedLocked(int which) {
  State &s = state();
  const size_t n = s.used[which];
  if (!n)
    return;
  lockIo();
  FILE *f = std::fopen(logPath(which).c_str(), "ab");
  if (f) {
    std::fwrite(s.buf[which], 1, n, f);
    std::fclose(f);
  }
  unlockIo();
  s.used[which] = 0;
}

inline int &logFlag23(){
#ifdef __arm__
 static int flag=0;
#else
 static int flag=1;
#endif
 return flag;
}
inline bool logging23(){return __atomic_load_n(&logFlag23(),__ATOMIC_RELAXED)!=0;}
inline void toggle23(){__atomic_store_n(&logFlag23(),logging23()?0:1,__ATOMIC_RELAXED);}
inline void sanitizeNuls(char *text, size_t n) {
  if (!text)
    return;
  for (size_t i = 0; i < n; ++i) {
    if (text[i] == '\0')
      text[i] = '?';
  }
}

inline void line(int which, const char *fmt, ...) {
  if (!logging23() || which < 0 || which >= kLogCount || !fmt)
    return;
  char text[1280];
  va_list ap;
  va_start(ap, fmt);
  int len = std::vsnprintf(text, sizeof(text), fmt, ap);
  va_end(ap);
  if (len <= 0)
    return;
  size_t n = (size_t)len;
  if (n >= sizeof(text))
    n = sizeof(text) - 1;
  sanitizeNuls(text, n);
  if (n > 0 && text[n - 1] != '\n') {
    if (n < sizeof(text) - 1) text[n++] = '\n';
    else text[n - 1] = '\n';
  }
  State &s = state();
  lockBuf();
  if (n + s.used[which] > sizeof(s.buf[which]))
    writeFlushedLocked(which);
  if (n <= sizeof(s.buf[which]) - s.used[which]) {
    std::memcpy(s.buf[which] + s.used[which], text, n);
    s.used[which] += n;
  }
  unlockBuf();
}

inline void flush(int which) {
  if (which < 0 || which >= kLogCount)
    return;
  lockBuf();
  writeFlushedLocked(which);
  unlockBuf();
}

inline void flushAll() {
  for (int i = 0; i < kLogCount; ++i)
    flush(i);
}

inline void flushCovers() { flush(kCovers); }

// Session identity: version/build, console model and a per-run session id.
// Written only when logging is enabled from settings (voluntary) and the log
// files are opened in append mode so earlier sessions are kept.
inline void sessionLine(const char *stage) {
  State &s = state();
  const uint64_t now = osGetTime();
  const uint64_t started = s.sessionStart ? s.sessionStart : now;
  line(kOpen,
       "reader open_id=%llu stage=%s page=-1 build=%s model=%s "
       "session=%08x start_ms=%llu elapsed_ms=%llu version=%s\n",
       (unsigned long long)__atomic_load_n(&s.openId, __ATOMIC_ACQUIRE), stage ? stage : "session",
       BUILD_NAME, s.new3ds ? "new3ds" : "old3ds", s.sessionId,
       (unsigned long long)started, (unsigned long long)(now - started),
       VERSION);
}

inline void sessionInit(bool new3ds) {
  State &s = state();
  if (s.sessionId)
    return;
  const uint64_t now = osGetTime();
  uint32_t id = (uint32_t)(now ^ (now >> 32)) ^ 0x5a173du;
  if (!id)
    id = 1u;
  s.sessionId = id;
  s.sessionStart = now;
  s.new3ds = new3ds;
  manga_net::Reset();
  sessionLine("session");
}

inline void sessionInfo() { sessionLine("session"); }

inline void httpf(const char *fmt, ...);

inline void sessionEnd() {
  if (state().sessionId)
    sessionLine("close_session");
  {
    // R08F2B: close the telemetry window with a delta summary so no request
    // is lost after the last reader Prepare (search, covers, late pages).
    const auto nm = manga_net::ReadDelta();
    httpf("net_summary scope=session_end req=%llu bytes=%llu new=%llu reused=%llu "
          "fail=%llu cancel=%llu retry=%llu redir=%llu timeout=%llu dedup_wait=%llu dedup_hit=%llu "
          "dns_ms=%llu tcp_ms=%llu tls_ms=%llu ttfb_ms=%llu xfer_ms=%llu "
          "total_ms=%llu parse_ms=%llu queue_ms=%llu\n",
          (unsigned long long)nm.requests, (unsigned long long)nm.bytes,
          (unsigned long long)nm.newConns, (unsigned long long)nm.reusedConns,
          (unsigned long long)nm.failures, (unsigned long long)nm.cancels, (unsigned long long)nm.retries,
          (unsigned long long)nm.redirects, (unsigned long long)nm.timeouts,
          (unsigned long long)nm.dedupWaits, (unsigned long long)nm.dedupHits,
          (unsigned long long)nm.dnsMsTotal, (unsigned long long)nm.tcpMsTotal,
          (unsigned long long)nm.tlsMsTotal, (unsigned long long)nm.ttfbMsTotal,
          (unsigned long long)nm.transferMsTotal, (unsigned long long)nm.totalMsTotal,
          (unsigned long long)nm.parseMsTotal, (unsigned long long)nm.queueWaitMsTotal);
  }
  flushAll();
}

inline uint32_t urlId(const char *text) {
  uint32_t h = 2166136261u;
  if (!text)
    return 0;
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(text);
       *p; ++p)
    h = (h ^ *p) * 16777619u;
  return h;
}
inline uint32_t urlId(const std::string &text) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < text.size(); ++i)
    h = (h ^ (unsigned char)text[i]) * 16777619u;
  return h;
}

inline uint64_t currentId() {
  return __atomic_load_n(&state().openId, __ATOMIC_ACQUIRE);
}

inline void memory(const char *stage, int page, const char *detail = "",
                   uint64_t cacheBytes = 0, int cachePages = -1,
                   uint64_t cacheCapacity = 0) {
  const struct mallinfo mi = mallinfo();
  unsigned long long used = (unsigned long long)(unsigned long)mi.uordblks;
  unsigned long long freeb = (unsigned long long)(unsigned long)mi.fordblks;
  unsigned long long arena = (unsigned long long)(unsigned long)mi.arena;
  unsigned long long freeChunks = (unsigned long long)(unsigned long)mi.ordblks;
  unsigned long long topFree = (unsigned long long)(unsigned long)mi.keepcost;
  unsigned long long linearFree = 0, regionFree = 0;
#ifdef __ARM_ARCH
  linearFree = (unsigned long long)linearSpaceFree();
  regionFree = (unsigned long long)osGetMemRegionFree(MEMREGION_ALL);
#endif
  // mallinfo exposes free bytes and free-chunk count, not largest block size.
  // heap_free_chunks and heap_top_free are the available fragmentation clues.
  line(kMemory,
       "memory open_id=%llu stage=%s page=%d heap_used=%llu heap_free=%llu "
       "heap_arena=%llu heap_free_chunks=%llu heap_top_free=%llu "
       "linear_free=%llu region_free=%llu cache_bytes=%llu cache_capacity=%llu cache_pages=%d "
       "detail=%s\n",
       (unsigned long long)currentId(), stage ? stage : "none", page, used,
       freeb, arena, freeChunks, topFree, linearFree, regionFree,
       (unsigned long long)cacheBytes, (unsigned long long)cacheCapacity,
       cachePages, detail ? detail : "");
}

inline void allocFailure(const char *where, size_t bytes, const char *reason) {
  const struct mallinfo mi = mallinfo();
  line(kMemory,
       "memory open_id=%llu stage=alloc_fail where=%s bytes=%llu reason=%s "
       "heap_used=%llu heap_free=%llu\n",
       (unsigned long long)currentId(), where ? where : "unknown",
       (unsigned long long)bytes, reason ? reason : "unknown",
       (unsigned long long)(unsigned long)mi.uordblks,
       (unsigned long long)(unsigned long)mi.fordblks);
}

inline void begin(const char *origin) {
  State &s = state();
  uint64_t id = (uint64_t)__sync_add_and_fetch(&s.nextOpen, 1);
  // Publish all per-open fields before the id that worker logs correlate on.
  s.origin = origin ? origin : "none";
  s.drawRequestedAt = 0;
  s.drawLogged = false;
  __atomic_store_n(&s.openStart, osGetTime(), __ATOMIC_RELEASE);
  __atomic_store_n(&s.openId, id, __ATOMIC_RELEASE);
  line(kOpen, "opening id=%llu origin=%s stage=begin page=-1 elapsed_ms=0\n",
       (unsigned long long)id, s.origin);
  memory("open_begin", -1);
}

inline void readerLog(const char *stage,int page,const char *fmt,...) {
  if (!logging23()) return;
  char extra[512]={};
  va_list args;
  va_start(args,fmt);
  std::vsnprintf(extra,sizeof(extra),fmt,args);
  va_end(args);
  line(kOpen,"reader open_id=%llu stage=%s page=%d %s\n",
       (unsigned long long)currentId(),stage,page,extra);
}
inline void eventf(const char *stage, int page, const char *fmt, ...) {
  State &s = state();
  const uint64_t started = __atomic_load_n(&s.openStart, __ATOMIC_ACQUIRE);
  if (!started || !stage)
    return;
  char extra[512] = "";
  if (fmt) {
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(extra, sizeof(extra), fmt, ap);
    va_end(ap);
  }
  line(kOpen,
       "opening id=%llu origin=%s stage=%s page=%d elapsed_ms=%llu%s%s\n",
       (unsigned long long)__atomic_load_n(&s.openId, __ATOMIC_ACQUIRE),
       s.origin, stage, page,
       (unsigned long long)(osGetTime() - started), extra[0] ? " " : "",
       extra);
}

inline void event(const char *stage, int page = -1) {
  eventf(stage, page, NULL);
}

inline void drawRequest(int page) {
  State &s = state();
  s.drawRequestedAt = osGetTime();
  if (__atomic_load_n(&s.openStart, __ATOMIC_ACQUIRE))event("draw_request",page);
  else line(kOpen,"turn open_id=%llu stage=request page=%d ms=%llu\n",
            (unsigned long long)currentId(),page,(unsigned long long)s.drawRequestedAt);
}

inline void finish(int page) {
  State &s = state();
  const uint64_t started = __atomic_load_n(&s.openStart, __ATOMIC_ACQUIRE);
  if (!started || s.drawLogged) {
    if(s.drawRequestedAt)line(kOpen,"turn open_id=%llu stage=ready page=%d wait_ms=%llu\n",
      (unsigned long long)currentId(),page,(unsigned long long)(osGetTime()-s.drawRequestedAt));
    s.drawRequestedAt=0;
    return;
  }
  uint64_t now = osGetTime();
  uint64_t elapsed = now - started;
  uint64_t wait = s.drawRequestedAt ? now - s.drawRequestedAt : 0;
  line(kOpen,
       "opening id=%llu origin=%s stage=draw page=%d elapsed_ms=%llu "
       "first_page_ms=%llu draw_wait_ms=%llu\n",
       (unsigned long long)__atomic_load_n(&s.openId, __ATOMIC_ACQUIRE),
       s.origin, page, (unsigned long long)elapsed,
       (unsigned long long)elapsed, (unsigned long long)wait);
  s.drawLogged = true;
  s.drawRequestedAt = 0;
  __atomic_store_n(&s.openStart, 0, __ATOMIC_RELEASE);
  memory("first_page", page);
}

inline void cancel(const char *reason = "cancelled") {
  State &s = state();
  const uint64_t started = __atomic_load_n(&s.openStart, __ATOMIC_ACQUIRE);
  if (started) {
    line(kOpen,
         "opening id=%llu origin=%s stage=cancel page=-1 elapsed_ms=%llu "
         "reason=%s\n",
         (unsigned long long)__atomic_load_n(&s.openId, __ATOMIC_ACQUIRE),
         s.origin, (unsigned long long)(osGetTime() - started),
         reason ? reason : "cancelled");
  }
  __atomic_store_n(&s.openStart, 0, __ATOMIC_RELEASE);
  s.drawRequestedAt = 0;
  flushAll();
}

inline void prediction(const char *stage, int page, uint32_t urlHash,
                       const char *reason = "", int status = -1,
                       int curl = -1, uint64_t ms = 0, uint32_t transferId = 0,
                       const char *extra = "") {
  line(kOpen,
       "prediction open_id=%llu stage=%s page=%d url_id=%08x reason=%s "
       "status=%d curl=%d elapsed_ms=%llu transfer_id=%u%s%s\n",
       (unsigned long long)currentId(), stage ? stage : "none", page, urlHash,
       reason ? reason : "", status, curl, (unsigned long long)ms, transferId,
       extra && *extra ? " " : "", extra ? extra : "");
}

inline void chapter(const char *kind, int dir, int fromPos, int toPos,
                    int page, uint32_t chapterHash, uint64_t ms = 0,
                    const char *extra = "") {
  line(kOpen,
       "chapter open_id=%llu stage=%s dir=%d from_pos=%d to_pos=%d page=%d "
       "chapter_id=%08x elapsed_ms=%llu%s%s\n",
       (unsigned long long)currentId(), kind ? kind : "change", dir, fromPos,
       toPos, page, chapterHash, (unsigned long long)ms,
       extra && *extra ? " " : "", extra ? extra : "");
}

// R08F2B: every HTTP/cover line carries a trailing t_ms=<osGetTime() ms>
// so operations logged from different threads and files can be correlated.
inline void appendTimestamp(char *text, size_t cap, size_t len) {
  if (!text || len == 0 || len >= cap)
    return;
  size_t end = len;
  if (end && text[end - 1] == '\n')
    --end;
  const int extra = std::snprintf(text + end, cap - end, " t_ms=%llu\n",
                                  (unsigned long long)osGetTime());
  if (extra <= 0 && end < cap - 1)
    text[end] = '\0';
}

inline void httpf(const char *fmt, ...) {
  if (!fmt)
    return;
  char text[1200];
  va_list ap;
  va_start(ap, fmt);
  int len = std::vsnprintf(text, sizeof(text), fmt, ap);
  va_end(ap);
  if (len <= 0)
    return;
  size_t n = (size_t)len;
  if (n >= sizeof(text))
    n = sizeof(text) - 1;
  sanitizeNuls(text, n);
  appendTimestamp(text, sizeof(text), n);
  line(kHttp, "%s", text);
}

inline void coverf(const char *fmt, ...) {
  if (!fmt)
    return;
  char text[832];
  va_list ap;
  va_start(ap, fmt);
  int len = std::vsnprintf(text, sizeof(text), fmt, ap);
  va_end(ap);
  if (len <= 0)
    return;
  size_t n = (size_t)len;
  if (n >= sizeof(text))
    n = sizeof(text) - 1;
  sanitizeNuls(text, n);
  appendTimestamp(text, sizeof(text), n);
  line(kCovers, "%s", text);
}

} // namespace audit19

#else

// Non-3DS host builds that compile individual modules without the console
// stubs use the same call sites as harmless no-ops.
#include <string>
namespace audit19 {
inline uint32_t urlId(const char *) { return 0; }
inline uint32_t urlId(const std::string &) { return 0; }
inline uint64_t currentId() { return 0; }
inline bool logging23(){return false;}
inline void toggle23(){}
inline void sessionInit(bool) {}
inline void sessionInfo() {}
inline void sessionEnd() {}
inline void flushAll() {}
inline void flushCovers() {}
inline void memory(const char *, int, const char * = "", uint64_t = 0,
                   int = -1, uint64_t = 0) {}
inline void allocFailure(const char *, size_t, const char *) {}
inline void begin(const char *) {}
inline void readerLog(const char *,int,const char *,...) {}
inline void eventf(const char *, int, const char *, ...) {}
inline void event(const char *, int = -1) {}
inline void drawRequest(int) {}
inline void finish(int) {}
inline void cancel(const char * = "cancelled") {}
inline void prediction(const char *, int, uint32_t, const char * = "",
                       int = -1, int = -1, uint64_t = 0, uint32_t = 0,
                       const char * = "") {}
inline void chapter(const char *, int, int, int, int, uint32_t, uint64_t = 0,
                    const char * = "") {}
inline void httpf(const char *, ...) {}
inline void coverf(const char *, ...) {}
} // namespace audit19

#endif
