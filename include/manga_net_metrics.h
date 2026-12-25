// Lightweight, lock-free network telemetry for R08F2/R08F2B.
// Safe to include from both Nintendo 3DS and host test builds.
// Zero SD I/O and zero heap allocations in hot paths.
// R08F2B changes:
//  - RecordHttp takes an explicit `ok` flag: a request that failed before a
//    connection was established is neither "new" nor "reused".
//  - ReadDelta() returns the counters since the previous ReadDelta() call so
//    summaries are deltas, not ever-growing cumulative totals.
// R08F2C: `cancelled` separates voluntary curl=42 aborts from real failures.
#pragma once

#include <atomic>
#include <cstdint>

namespace manga_net {

struct Snapshot {
  uint64_t requests = 0;
  uint64_t bytes = 0;
  uint64_t newConns = 0;
  uint64_t reusedConns = 0;
  uint64_t failures = 0;
  uint64_t cancels = 0;
  uint64_t retries = 0;
  uint64_t redirects = 0;
  uint64_t timeouts = 0;
  uint64_t dedupWaits = 0;
  uint64_t dedupHits = 0;
  uint64_t dnsMsTotal = 0;
  uint64_t tcpMsTotal = 0;
  uint64_t tlsMsTotal = 0;
  uint64_t ttfbMsTotal = 0;
  uint64_t transferMsTotal = 0;
  uint64_t totalMsTotal = 0;
  uint64_t parseMsTotal = 0;
  uint64_t queueWaitMsTotal = 0;
};

struct Counters {
  std::atomic<uint64_t> requests{0};
  std::atomic<uint64_t> bytes{0};
  std::atomic<uint64_t> newConns{0};
  std::atomic<uint64_t> reusedConns{0};
  std::atomic<uint64_t> failures{0};
  std::atomic<uint64_t> cancels{0};
  std::atomic<uint64_t> retries{0};
  std::atomic<uint64_t> redirects{0};
  std::atomic<uint64_t> timeouts{0};
  std::atomic<uint64_t> dedupWaits{0};
  std::atomic<uint64_t> dedupHits{0};
  std::atomic<uint64_t> dnsMsTotal{0};
  std::atomic<uint64_t> tcpMsTotal{0};
  std::atomic<uint64_t> tlsMsTotal{0};
  std::atomic<uint64_t> ttfbMsTotal{0};
  std::atomic<uint64_t> transferMsTotal{0};
  std::atomic<uint64_t> totalMsTotal{0};
  std::atomic<uint64_t> parseMsTotal{0};
  std::atomic<uint64_t> queueWaitMsTotal{0};
};

inline Counters &global() {
  static Counters c;
  return c;
}

inline void RecordHttp(uint64_t bytes, long newConns, long redirects,
                       bool timedOut, bool retried,
                       long dnsMs, long tcpMs, long tlsMs,
                       long ttfbMs, long totalMs, bool ok = true,
                       bool cancelled = false) {
  Counters &c = global();
  c.requests.fetch_add(1, std::memory_order_relaxed);
  c.bytes.fetch_add(bytes, std::memory_order_relaxed);
  if (newConns > 0) c.newConns.fetch_add((uint64_t)newConns, std::memory_order_relaxed);
  else if (ok) c.reusedConns.fetch_add(1, std::memory_order_relaxed);
  if (cancelled) c.cancels.fetch_add(1, std::memory_order_relaxed);
  else if (!ok) c.failures.fetch_add(1, std::memory_order_relaxed);
  if (redirects > 0) c.redirects.fetch_add((uint64_t)redirects, std::memory_order_relaxed);
  if (timedOut) c.timeouts.fetch_add(1, std::memory_order_relaxed);
  if (retried) c.retries.fetch_add(1, std::memory_order_relaxed);
  if (dnsMs > 0) c.dnsMsTotal.fetch_add((uint64_t)dnsMs, std::memory_order_relaxed);
  if (tcpMs > 0) c.tcpMsTotal.fetch_add((uint64_t)tcpMs, std::memory_order_relaxed);
  if (tlsMs > 0) c.tlsMsTotal.fetch_add((uint64_t)tlsMs, std::memory_order_relaxed);
  if (ttfbMs > 0) c.ttfbMsTotal.fetch_add((uint64_t)ttfbMs, std::memory_order_relaxed);
  const long xferMs = (totalMs > ttfbMs && ttfbMs > 0) ? (totalMs - ttfbMs) : 0;
  if (xferMs > 0) c.transferMsTotal.fetch_add((uint64_t)xferMs, std::memory_order_relaxed);
  if (totalMs > 0) c.totalMsTotal.fetch_add((uint64_t)totalMs, std::memory_order_relaxed);
}

inline void RecordParse(long parseMs) {
  if (parseMs > 0) global().parseMsTotal.fetch_add((uint64_t)parseMs, std::memory_order_relaxed);
}

inline void RecordQueueWait(long waitMs) {
  if (waitMs > 0) global().queueWaitMsTotal.fetch_add((uint64_t)waitMs, std::memory_order_relaxed);
}

inline void RecordDedupWait() {
  global().dedupWaits.fetch_add(1, std::memory_order_relaxed);
}

inline void RecordDedupHit() {
  global().dedupHits.fetch_add(1, std::memory_order_relaxed);
}

inline Snapshot Read() {
  Counters &c = global();
  Snapshot s;
  s.requests = c.requests.load(std::memory_order_relaxed);
  s.bytes = c.bytes.load(std::memory_order_relaxed);
  s.newConns = c.newConns.load(std::memory_order_relaxed);
  s.reusedConns = c.reusedConns.load(std::memory_order_relaxed);
  s.failures = c.failures.load(std::memory_order_relaxed);
  s.cancels = c.cancels.load(std::memory_order_relaxed);
  s.retries = c.retries.load(std::memory_order_relaxed);
  s.redirects = c.redirects.load(std::memory_order_relaxed);
  s.timeouts = c.timeouts.load(std::memory_order_relaxed);
  s.dedupWaits = c.dedupWaits.load(std::memory_order_relaxed);
  s.dedupHits = c.dedupHits.load(std::memory_order_relaxed);
  s.dnsMsTotal = c.dnsMsTotal.load(std::memory_order_relaxed);
  s.tcpMsTotal = c.tcpMsTotal.load(std::memory_order_relaxed);
  s.tlsMsTotal = c.tlsMsTotal.load(std::memory_order_relaxed);
  s.ttfbMsTotal = c.ttfbMsTotal.load(std::memory_order_relaxed);
  s.transferMsTotal = c.transferMsTotal.load(std::memory_order_relaxed);
  s.totalMsTotal = c.totalMsTotal.load(std::memory_order_relaxed);
  s.parseMsTotal = c.parseMsTotal.load(std::memory_order_relaxed);
  s.queueWaitMsTotal = c.queueWaitMsTotal.load(std::memory_order_relaxed);
  return s;
}

// Last delta baseline. Not touched by hot-path recording.
inline Snapshot &deltaLast() {
  static Snapshot last;
  return last;
}

inline std::atomic_flag &deltaLock() {
  static std::atomic_flag flag = ATOMIC_FLAG_INIT;
  return flag;
}

inline void Reset() {
  Counters &c = global();
  c.requests.store(0, std::memory_order_relaxed);
  c.bytes.store(0, std::memory_order_relaxed);
  c.newConns.store(0, std::memory_order_relaxed);
  c.reusedConns.store(0, std::memory_order_relaxed);
  c.failures.store(0, std::memory_order_relaxed);
  c.cancels.store(0, std::memory_order_relaxed);
  c.retries.store(0, std::memory_order_relaxed);
  c.redirects.store(0, std::memory_order_relaxed);
  c.timeouts.store(0, std::memory_order_relaxed);
  c.dedupWaits.store(0, std::memory_order_relaxed);
  c.dedupHits.store(0, std::memory_order_relaxed);
  c.dnsMsTotal.store(0, std::memory_order_relaxed);
  c.tcpMsTotal.store(0, std::memory_order_relaxed);
  c.tlsMsTotal.store(0, std::memory_order_relaxed);
  c.ttfbMsTotal.store(0, std::memory_order_relaxed);
  c.transferMsTotal.store(0, std::memory_order_relaxed);
  c.totalMsTotal.store(0, std::memory_order_relaxed);
  c.parseMsTotal.store(0, std::memory_order_relaxed);
  c.queueWaitMsTotal.store(0, std::memory_order_relaxed);
  // Reset the delta baseline as well.
  Snapshot z;
  deltaLast() = z;
}

// Returns the activity since the previous call. Called only on logging paths
// (reader open, session end), never per frame or per transfer.
inline Snapshot ReadDelta() {
  while (deltaLock().test_and_set(std::memory_order_acquire)) {
  }
  const Snapshot cur = Read();
  Snapshot &last = deltaLast();
  Snapshot d;
  d.requests = cur.requests - last.requests;
  d.bytes = cur.bytes - last.bytes;
  d.newConns = cur.newConns - last.newConns;
  d.reusedConns = cur.reusedConns - last.reusedConns;
  d.failures = cur.failures - last.failures;
  d.cancels = cur.cancels - last.cancels;
  d.retries = cur.retries - last.retries;
  d.redirects = cur.redirects - last.redirects;
  d.timeouts = cur.timeouts - last.timeouts;
  d.dedupWaits = cur.dedupWaits - last.dedupWaits;
  d.dedupHits = cur.dedupHits - last.dedupHits;
  d.dnsMsTotal = cur.dnsMsTotal - last.dnsMsTotal;
  d.tcpMsTotal = cur.tcpMsTotal - last.tcpMsTotal;
  d.tlsMsTotal = cur.tlsMsTotal - last.tlsMsTotal;
  d.ttfbMsTotal = cur.ttfbMsTotal - last.ttfbMsTotal;
  d.transferMsTotal = cur.transferMsTotal - last.transferMsTotal;
  d.totalMsTotal = cur.totalMsTotal - last.totalMsTotal;
  d.parseMsTotal = cur.parseMsTotal - last.parseMsTotal;
  d.queueWaitMsTotal = cur.queueWaitMsTotal - last.queueWaitMsTotal;
  last = cur;
  deltaLock().clear(std::memory_order_release);
  return d;
}

} // namespace manga_net
