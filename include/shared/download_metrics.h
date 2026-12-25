// R11C-DOWNLOAD-FINAL: lightweight download metrics (active only with debug logs).
// Pure C++11 header (zero 3DS dependencies). Zero SD I/O in hot paths.
//
// Phase semantics (P4):
//   net_wall_ms   HTTP transfer wall time measured around libcurl completion
//   gap_ms        time between this transfer start and the previous completion
//   val_ms        image completeness probe
//   crc_ms        CRC-32 of the page payload
//   proc_ms       packing/copy time inside AddStoredFile (not fwrite)
//   write_ms      wall time INSIDE fwrite only (never queue/thread waits)
//   w_calls       fwrite calls issued by this page add (0 if buffered)
//   w_bytes       bytes passed to fwrite by this page add
//   w_wait_ms     time the writer thread waited in the queue for this page
//   flush_ms/sync_ms/close_ms/rename_ms/verify_ms  per-chapter finalization
//   ui_ms         interface redraw time
//   total_ms      real chapter wall time (download_chapter line)
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <cstdio>
#include <string>

namespace download_metrics {

struct PageSample {
  char provider = '?';
  int chapterIndex = 0;
  int chapterTotal = 0;
  int pageIndex = 0; // 1-based
  int pageTotal = 0;
  const char *result = "ok"; // ok, http, cancel, invalid_image, io, size
  long httpStatus = 0;
  int curlCode = 0;
  size_t bytes = 0;
  bool reusedConn = false;
  int activeConns = 1;
  int retries = 0;
  uint64_t dnsMs = 0;
  uint64_t connMs = 0;
  uint64_t tlsMs = 0;
  uint64_t ttfbMs = 0;
  uint64_t xferMs = 0;
  uint64_t netWallMs = 0;
  uint64_t gapMs = 0;
  uint64_t validateMs = 0;
  uint64_t procMs = 0;
  uint64_t crcMs = 0;
  uint64_t compMs = 0;
  uint64_t writeMs = 0;
  uint64_t writeCalls = 0;
  uint64_t writeBytes = 0;
  uint64_t writerWaitMs = 0;
  uint64_t syncMs = 0;
  uint64_t uiMs = 0;
  uint64_t totalMs = 0;
  uint64_t ramKiB = 0;
  uint64_t ramPeakKiB = 0;
};

struct ChapterSummary {
  char provider = '?';
  int chapterIndex = 0;
  int chapterTotal = 0;
  int pages = 0;
  int writtenPages = 0;
  uint64_t bytes = 0;
  uint64_t zipBytes = 0;
  uint32_t zipEntries = 0;
  const char *mode = "seq"; // seq, pipe2
  int inFlight = 1;
  int attempts = 1;
  int retries = 0;
  int cancels = 0;
  int newConns = 0;
  int reusedConns = 0;
  uint32_t seeks = 0;
  uint32_t writeCalls = 0;
  uint64_t writeBytes = 0;
  uint64_t maxWriteCallMs = 0;
  uint64_t maxWriteCallBytes = 0;
  uint64_t resolveMs = 0;
  uint64_t netMs = 0;
  uint64_t validateMs = 0;
  uint64_t crcMs = 0;
  uint64_t writeMs = 0;
  uint64_t flushMs = 0;
  uint64_t syncMs = 0;
  uint64_t closeMs = 0;
  uint64_t verifyMs = 0;
  uint64_t renameMs = 0;
  uint64_t writerWaitMs = 0;
  uint64_t drainWaitMs = 0;
  uint64_t uiMs = 0;
  uint64_t libraryMs = 0;
  uint64_t coverMs = 0;
  uint64_t totalMs = 0;
  uint64_t ramPeakKiB = 0;
  const char *failStage = "ok"; // ok|open|offer|write|drain|count|finish|verify|publish|...
  int failErrno = 0;
  int failPage = -1; // 0-based first missing/failed page or -1
};

inline char SafeProvider(char p) {
  return (p >= 'A' && p <= 'Z') || (p >= 'a' && p <= 'z') || (p >= '0' && p <= '9') ? p : '?';
}

inline double EffectiveKiBs(uint64_t bytes, uint64_t ms) {
  if (bytes == 0 || ms == 0)
    return 0.0;
  return (double)bytes * 1000.0 / (1024.0 * (double)ms);
}

inline std::string FormatPage(const PageSample &s) {
  char buf[900];
  const double kibs = EffectiveKiBs((uint64_t)s.bytes, s.netWallMs > 0 ? s.netWallMs : s.totalMs);
  std::snprintf(buf, sizeof(buf),
                "download_page provider=%c ch=%d/%d page=%d/%d result=%s status=%ld curl=%d "
                "bytes=%lu conn=%s active=%d reused=%d retry=%d "
                "dns_ms=%llu conn_ms=%llu tls_ms=%llu ttfb_ms=%llu xfer_ms=%llu net_wall_ms=%llu "
                "gap_ms=%llu val_ms=%llu proc_ms=%llu crc_ms=%llu comp_ms=%llu write_ms=%llu "
                "w_calls=%llu w_bytes=%llu w_wait_ms=%llu sync_ms=%llu ui_ms=%llu total_ms=%llu "
                "kibs=%.1f ram_kb=%llu ram_peak_kb=%llu\n",
                SafeProvider(s.provider), s.chapterIndex, s.chapterTotal,
                s.pageIndex, s.pageTotal, s.result ? s.result : "unknown",
                s.httpStatus, s.curlCode, (unsigned long)s.bytes,
                s.reusedConn ? "reuse" : "new", s.activeConns, s.reusedConn ? 1 : 0, s.retries,
                (unsigned long long)s.dnsMs, (unsigned long long)s.connMs,
                (unsigned long long)s.tlsMs, (unsigned long long)s.ttfbMs,
                (unsigned long long)s.xferMs, (unsigned long long)s.netWallMs,
                (unsigned long long)s.gapMs, (unsigned long long)s.validateMs,
                (unsigned long long)s.procMs, (unsigned long long)s.crcMs,
                (unsigned long long)s.compMs, (unsigned long long)s.writeMs,
                (unsigned long long)s.writeCalls, (unsigned long long)s.writeBytes,
                (unsigned long long)s.writerWaitMs, (unsigned long long)s.syncMs,
                (unsigned long long)s.uiMs, (unsigned long long)s.totalMs, kibs,
                (unsigned long long)s.ramKiB, (unsigned long long)s.ramPeakKiB);
  return std::string(buf);
}

inline std::string FormatChapter(const ChapterSummary &c) {
  char buf[1100];
  const double kibs = EffectiveKiBs(c.bytes, c.totalMs);
  std::snprintf(buf, sizeof(buf),
                "download_chapter provider=%c ch=%d/%d pages=%d written=%d bytes=%llu zip_bytes=%llu "
                "zip_entries=%u mode=%s in_flight=%d attempts=%d retries=%d cancels=%d "
                "new_conn=%d reused_conn=%d seeks=%u "
                "resolve_ms=%llu net_ms=%llu val_ms=%llu crc_ms=%llu write_ms=%llu "
                "w_calls=%u w_bytes=%llu w_max_ms=%llu w_max_bytes=%llu "
                "w_wait_ms=%llu drain_wait_ms=%llu flush_ms=%llu sync_ms=%llu close_ms=%llu "
                "verify_ms=%llu rename_ms=%llu ui_ms=%llu lib_ms=%llu cover_ms=%llu "
                "total_ms=%llu kibs=%.1f ram_peak_kb=%llu "
                "fail_stage=%s fail_errno=%d fail_page=%d\n",
                SafeProvider(c.provider), c.chapterIndex, c.chapterTotal,
                c.pages, c.writtenPages, (unsigned long long)c.bytes,
                (unsigned long long)c.zipBytes, (unsigned)c.zipEntries,
                c.mode ? c.mode : "seq", c.inFlight, c.attempts, c.retries, c.cancels,
                c.newConns, c.reusedConns, (unsigned)c.seeks,
                (unsigned long long)c.resolveMs, (unsigned long long)c.netMs,
                (unsigned long long)c.validateMs, (unsigned long long)c.crcMs,
                (unsigned long long)c.writeMs, (unsigned)c.writeCalls,
                (unsigned long long)c.writeBytes, (unsigned long long)c.maxWriteCallMs,
                (unsigned long long)c.maxWriteCallBytes,
                (unsigned long long)c.writerWaitMs, (unsigned long long)c.drainWaitMs,
                (unsigned long long)c.flushMs, (unsigned long long)c.syncMs,
                (unsigned long long)c.closeMs, (unsigned long long)c.verifyMs,
                (unsigned long long)c.renameMs, (unsigned long long)c.uiMs,
                (unsigned long long)c.libraryMs, (unsigned long long)c.coverMs,
                (unsigned long long)c.totalMs, kibs,
                (unsigned long long)c.ramPeakKiB,
                c.failStage ? c.failStage : "ok", c.failErrno, c.failPage);
  return std::string(buf);
}

inline std::string FormatError(char provider, int chapterIndex, int chapterTotal,
                               const char *stage, const char *detail,
                               int errNo, int writtenPages, int totalPages,
                               uint64_t bytes, long httpStatus, int curlCode) {
  char buf[640];
  std::snprintf(buf, sizeof(buf),
                "download_error provider=%c ch=%d/%d stage=%s errno=%d status=%ld curl=%d "
                "written=%d/%d bytes=%llu detail=%s\n",
                SafeProvider(provider), chapterIndex, chapterTotal,
                stage ? stage : "unknown", errNo, httpStatus, curlCode,
                writtenPages, totalPages, (unsigned long long)bytes,
                detail ? detail : "");
  return std::string(buf);
}

// Defensive log sanitizer: replaces any embedded NUL bytes inside a formatted
// message (before the terminating NUL) so a stray '%c' with '\0' can never
// truncate the line or eat its trailing '\n'.
inline void SanitizeEmbeddedNuls(char *buf, size_t len) {
  if (!buf)
    return;
  for (size_t i = 0; i < len; ++i) {
    if (buf[i] == '\0')
      buf[i] = '?';
  }
}

} // namespace download_metrics
