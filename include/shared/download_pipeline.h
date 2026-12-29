// R11C-DOWNLOAD-FINAL (base R11B): bounded hardware-aware download pipeline, ordered
// page queue, staging and chapter commit session.
//
// Pure C++11 header (zero 3DS-only APIs in host mode) so host/ASan/UBSan/TSan
// tests exercise the exact production orchestration used for downloads:
//   - OrderedPageQueue: bounded, thread-safe, strictly ordered commit queue.
//   - ChapterStaging: producer-side overflow that NEVER drops pages (the R11
//     firmware regression dropped the last page(s) of every chapter because
//     held pages were discarded at loop exit).
//   - ChapterCommitSession: owns the FastCbzWriter, queue, staging, optional
//     dedicated writer thread, drain/finalize lifecycle and per-write metrics.
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "shared/fast_cbz_writer.h"

#ifdef __3DS__
#include <3ds.h>
#else
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#endif

namespace download_pipeline {

inline void SleepMs(int ms) {
  if (ms <= 0)
    return;
#ifdef __3DS__
  svcSleepThread((s64)ms * 1000000LL);
#else
  std::this_thread::sleep_for(std::chrono::milliseconds(ms));
#endif
}

// Same memory-pressure rule used at launch and before sleeping. Saturation
// avoids size_t overflow if a malformed/oversize input ever reaches a limit.
inline bool LaunchMemoryBlocked(size_t queued,size_t held,size_t cap,int ready) {
  return ready>0 && (queued>=cap || held>=cap-queued);
}
// When no HTTP transfer is active, don't impose a 15 ms artificial gap
// between pages that can be launched immediately. Backoff and writer
// pressure keep their original delay (and input/cancellation polling).
inline int IdleLaunchDelayMs(bool usableHandle,bool memoryBlocked,int eligiblePage) {
  return usableHandle&&!memoryBlocked&&eligiblePage>=0?0:15;
}

struct PipelineConfig {
  int maxInFlight = 1;            // concurrent HTTP transfers (1=Old3DS, 2=New3DS)
  int maxReadyPages = 1;          // pages waiting for ordered CBZ write
  size_t maxBufferedBytes = 4u * 1024u * 1024u;
  size_t writeBufferBytes = 256u * 1024u;
  int maxPageAttempts = 3;
  bool useWriterThread = false;   // overlap network transfer and SD write
  long curlBufferBytes = 65536L;
  long connectTimeoutMs = 8000L;
  long transferTimeoutMs = 30000L;
  long lowSpeedLimit = 1024L;
  long lowSpeedTimeSec = 10L;

  // Hardware-aware profile selector. Conservative on Old 3DS (minimal RAM,
  // 1 transfer, inline writes); optimized on New 3DS / New 2DS XL (2 persistent
  // transfers + bounded overlapped writer thread with a coalescing 4 MiB write
  // buffer so each page (and often two pages) goes to the SD in one fwrite).
  // Never uses >=3 connections by default.
  static PipelineConfig ForDevice(bool isNew3DS, char provider = '?') {
    PipelineConfig cfg;
    (void)provider;
    if (isNew3DS) {
      cfg.maxInFlight = 2;
      cfg.maxReadyPages = 2;
      cfg.maxBufferedBytes = 12u * 1024u * 1024u;
      cfg.writeBufferBytes = 4u * 1024u * 1024u;
      cfg.useWriterThread = true;
      cfg.curlBufferBytes = 102400L;
    } else {
      cfg.maxInFlight = 1;
      cfg.maxReadyPages = 1;
      cfg.maxBufferedBytes = 4u * 1024u * 1024u;
      cfg.writeBufferBytes = 256u * 1024u;
      cfg.useWriterThread = false;
      cfg.curlBufferBytes = 65536L;
    }
    return cfg;
  }

  // Polite per-provider cap: all 6 providers already support 2 concurrent
  // image fetches in R08/R09 online reader logs. Clamp defensively to [1, 2].
  static int ClampInFlight(int requested, bool isNew3DS) {
    const int hwCap = isNew3DS ? 2 : 1;
    if (requested < 1) return 1;
    if (requested > hwCap) return hwCap;
    return requested;
  }
};

inline bool IsTransientHttpStatus(long status) {
  return status == 408 || status == 425 || status == 429 ||
         status == 500 || status == 502 || status == 503 || status == 504;
}

inline bool IsTransientCurlError(int curlCode) {
  // Numeric libcurl codes kept dependency-free:
  // 6=COULDNT_RESOLVE_HOST, 7=COULDNT_CONNECT, 18=PARTIAL_FILE,
  // 28=OPERATION_TIMEDOUT, 35=SSL_CONNECT_ERROR, 52=GOT_NOTHING,
  // 55=SEND_ERROR, 56=RECV_ERROR, 92=HTTP2_STREAM.
  switch (curlCode) {
    case 6:
    case 7:
    case 18:
    case 28:
    case 35:
    case 52:
    case 55:
    case 56:
    case 92:
      return true;
    default:
      return false;
  }
}

inline bool ShouldRetryPage(int attemptsDone, int curlCode, long httpStatus, bool cancelled) {
  if (cancelled || attemptsDone >= 3)
    return false;
  if (curlCode != 0)
    return IsTransientCurlError(curlCode);
  return IsTransientHttpStatus(httpStatus);
}

inline uint32_t PageRetryBackoffMs(int attemptsDone, long httpStatus = 0) {
  if (attemptsDone <= 0) return 0u;
  if (httpStatus == 429) return attemptsDone == 1 ? 800u : 1800u;
  return attemptsDone == 1 ? 250u : 700u;
}

// Dynamic SD free-space estimate: avoids falsely rejecting small/normal
// chapters while retaining an 8 MiB safety reserve for app state and metadata.
inline uint64_t DynamicChapterEstimateBytes(uint64_t observedAvgChapterBytes,
                                            uint64_t fallbackBytes = 8ull * 1024ull * 1024ull) {
  if (observedAvgChapterBytes == 0)
    return fallbackBytes;
  const uint64_t kMin = 2ull * 1024ull * 1024ull;
  const uint64_t kMax = 32ull * 1024ull * 1024ull;
  return std::max(kMin, std::min(kMax, observedAvgChapterBytes));
}

inline bool HasSpaceForSingleChapter(uint64_t freeBytes, uint64_t reserveBytes, uint64_t estimateBytes) {
  if (freeBytes < reserveBytes)
    return false;
  return (freeBytes - reserveBytes) >= estimateBytes;
}

// Completed page payload transferred from network producer to ordered CBZ writer.
struct ReadyPage {
  int index = -1;
  std::string data;
  std::string entryName;
  long httpStatus = 0;
  int curlCode = 0;
  bool reusedConn = false;
  int activeConns = 1;
  int retries = 0;
  uint64_t dnsMs = 0;
  uint64_t connMs = 0;
  uint64_t tlsMs = 0;
  uint64_t ttfbMs = 0;
  uint64_t xferMs = 0;
  uint64_t netWallMs = 0;
  uint64_t validateMs = 0;
  uint64_t gapMs = 0;
  uint64_t enqueuedAtMs = 0;
};

enum class PushResult { Accepted = 0, Full = 1, Rejected = 2 };

// Bounded, thread-safe, strictly ordered commit queue.
// Producers may push completed pages out of order (e.g., page 2 before page 1).
// The single consumer ALWAYS pops in ascending index order: 0, 1, 2, ...
//
// Memory bound: total bytes held in waiting pages <= maxBufferedBytes, EXCEPT
// a single oversized page is admitted only when it is the next expected page
// and the queue is currently empty (prevents deadlock on large pages).
class OrderedPageQueue {
 public:
  OrderedPageQueue(size_t maxReadyPages, size_t maxBufferedBytes)
      : maxReadyPages_(std::max<size_t>(1u, maxReadyPages)),
        maxBufferedBytes_(std::max<size_t>(64u * 1024u, maxBufferedBytes)) {
#ifdef __3DS__
    LightLock_Init(&lock_);
    LightEvent_Init(&notEmpty_, RESET_ONESHOT);
    LightEvent_Init(&notFull_, RESET_ONESHOT);
#endif
  }

  void Reset(size_t maxReadyPages, size_t maxBufferedBytes) {
    Lock();
    pages_.clear();
    nextIndex_ = 0;
    bufferedBytes_ = 0;
    peakBytes_ = 0;
    peakCount_ = 0;
    closed_ = false;
    cancelled_ = false;
    incomplete_ = false;
    missingIndex_ = -1;
    error_.clear();
    maxReadyPages_ = std::max<size_t>(1u, maxReadyPages);
    maxBufferedBytes_ = std::max<size_t>(64u * 1024u, maxBufferedBytes);
    Unlock();
  }

  // A retry of the missing ordered head must be allowed to reach the writer.
  // Future pages cannot drain until this head arrives; otherwise memory
  // pressure plus a transient head error can stall the entire chapter.
  // Inspect bytes, queue position and head presence under one lock. The only
  // exception is the same single head already guaranteed admission below.
  bool CanLaunch(int pageIndex, size_t heldBytes) const {
    LockConst();
    const bool missingHead = pageIndex == nextIndex_ && pages_.find(nextIndex_) == pages_.end();
    const bool allowed = pageIndex >= nextIndex_ && !cancelled_ && !closed_ &&
      (missingHead || !LaunchMemoryBlocked(bufferedBytes_,heldBytes,maxBufferedBytes_,(int)pages_.size()));
    UnlockConst();
    return allowed;
  }

  // Expected total page count (0 = unknown, legacy behaviour). Used so Close()
  // can distinguish "all pages delivered" from "closed with a gap".
  void SetExpected(int expectedPages) {
    Lock();
    expected_ = expectedPages > 0 ? expectedPages : 0;
    Unlock();
  }

  // Non-blocking check for producer: can we admit a new page of `pageBytes`
  // (or start an in-flight download knowing our current buffered usage)?
  bool CanAccept(size_t pageBytes, int pageIndex) const {
    LockConst();
    const bool ok = CanAcceptLocked(pageBytes, pageIndex);
    UnlockConst();
    return ok;
  }

  // Non-blocking offer. Distinguishes a full queue (caller may hold the page
  // and retry later) from a rejected page (cancelled/closed/duplicate/Bad index).
  PushResult Offer(ReadyPage &&page) {
    bool headReady = false;
    Lock();
    const PushResult r = OfferLocked(std::move(page), headReady);
    Unlock();
    if (headReady) SignalNotEmpty();
    return r;
  }

  // Push a page out-of-order. Returns true only if it was queued now.
  bool TryPush(ReadyPage &&page) {
    return Offer(std::move(page)) == PushResult::Accepted;
  }

  // Blocking push for host/multi-producer tests. Returns false on cancel/close.
  bool PushWait(ReadyPage &&page) {
#ifdef __3DS__
    for (;;) {
      bool headReady = false;
      Lock();
      const PushResult r = OfferLocked(std::move(page), headReady);
      Unlock();
      if (headReady) SignalNotEmpty();
      if (r == PushResult::Accepted) return true;
      if (r == PushResult::Rejected) return false;
      LightEvent_WaitTimeout(&notFull_, 50000000LL); // 50 ms
    }
#else
    std::unique_lock<std::mutex> lk(mu_);
    cvFull_.wait(lk, [&]() {
      return cancelled_ || closed_ || page.index < nextIndex_ ||
             pages_.find(page.index) != pages_.end() ||
             (expected_ > 0 && page.index >= expected_) ||
             CanAcceptLocked(page.data.size(), page.index);
    });
    if (cancelled_ || closed_ || page.index < nextIndex_ ||
        pages_.find(page.index) != pages_.end() ||
        (expected_ > 0 && page.index >= expected_))
      return false;
    const size_t sz = page.data.size();
    bufferedBytes_ += sz;
    if (bufferedBytes_ > peakBytes_) peakBytes_ = bufferedBytes_;
    pages_[page.index] = std::move(page);
    if (pages_.size() > peakCount_) peakCount_ = pages_.size();
    if (pages_.find(nextIndex_) != pages_.end()) cvEmpty_.notify_one();
    return true;
#endif
  }

  // Consumer pops strictly `nextIndex_`. Returns false when cancelled, or when
  // closed and no further sequential page is available. If the queue was closed
  // before all `expected_` pages arrived, Incomplete() becomes true and
  // MissingIndex() reports the first absent page (never silently skipped).
  bool PopWait(ReadyPage &out) {
#ifdef __3DS__
    for (;;) {
      Lock();
      if (cancelled_) {
        Unlock();
        return false;
      }
      auto it = pages_.find(nextIndex_);
      if (it != pages_.end()) {
        out = std::move(it->second);
        const size_t sz = out.data.size();
        bufferedBytes_ = (bufferedBytes_ >= sz) ? (bufferedBytes_ - sz) : 0;
        pages_.erase(it);
        ++nextIndex_;
        Unlock();
        SignalNotFull();
        return true;
      }
      if (closed_) {
        if (expected_ > 0 && nextIndex_ < expected_) {
          incomplete_ = true;
          if (missingIndex_ < 0) missingIndex_ = nextIndex_;
        }
        Unlock();
        return false;
      }
      Unlock();
      LightEvent_WaitTimeout(&notEmpty_, 50000000LL); // 50 ms
    }
#else
    std::unique_lock<std::mutex> lk(mu_);
    cvEmpty_.wait(lk, [&]() {
      return cancelled_ || closed_ || pages_.find(nextIndex_) != pages_.end();
    });
    if (cancelled_)
      return false;
    auto it = pages_.find(nextIndex_);
    if (it != pages_.end()) {
      out = std::move(it->second);
      const size_t sz = out.data.size();
      bufferedBytes_ = (bufferedBytes_ >= sz) ? (bufferedBytes_ - sz) : 0;
      pages_.erase(it);
      ++nextIndex_;
      cvFull_.notify_all();
      return true;
    }
    if (expected_ > 0 && nextIndex_ < expected_) {
      incomplete_ = true;
      if (missingIndex_ < 0) missingIndex_ = nextIndex_;
    }
    return false;
#endif
  }

  // Non-blocking pop for single-threaded mode (Old 3DS / inline commit).
  bool TryPop(ReadyPage &out) {
    Lock();
    if (cancelled_) {
      Unlock();
      return false;
    }
    auto it = pages_.find(nextIndex_);
    if (it == pages_.end()) {
      Unlock();
      return false;
    }
    out = std::move(it->second);
    const size_t sz = out.data.size();
    bufferedBytes_ = (bufferedBytes_ >= sz) ? (bufferedBytes_ - sz) : 0;
    pages_.erase(it);
    ++nextIndex_;
    Unlock();
    SignalNotFull();
    return true;
  }

  void Close() {
#ifdef __3DS__
    Lock();
    closed_ = true;
    Unlock();
    SignalNotEmpty();
    SignalNotFull();
#else
    std::lock_guard<std::mutex> lk(mu_);
    closed_ = true;
    cvEmpty_.notify_all();
    cvFull_.notify_all();
#endif
  }

  void Cancel(const std::string &reason = "") {
#ifdef __3DS__
    Lock();
    cancelled_ = true;
    if (!reason.empty() && error_.empty()) error_ = reason;
    pages_.clear();
    bufferedBytes_ = 0;
    Unlock();
    SignalNotEmpty();
    SignalNotFull();
#else
    std::lock_guard<std::mutex> lk(mu_);
    cancelled_ = true;
    if (!reason.empty() && error_.empty()) error_ = reason;
    pages_.clear();
    bufferedBytes_ = 0;
    cvEmpty_.notify_all();
    cvFull_.notify_all();
#endif
  }

  bool IsCancelled() const {
    LockConst();
    const bool c = cancelled_;
    UnlockConst();
    return c;
  }

  bool IsClosed() const {
    LockConst();
    const bool c = closed_;
    UnlockConst();
    return c;
  }

  bool Incomplete() const {
    LockConst();
    const bool v = incomplete_;
    UnlockConst();
    return v;
  }

  int MissingIndex() const {
    LockConst();
    const int v = missingIndex_;
    UnlockConst();
    return v;
  }

  std::string Error() const {
    LockConst();
    const std::string e = error_;
    UnlockConst();
    return e;
  }

  int NextIndex() const {
    LockConst();
    const int n = nextIndex_;
    UnlockConst();
    return n;
  }

  int ExpectedCount() const {
    LockConst();
    const int e = expected_;
    UnlockConst();
    return e;
  }

  size_t ReadyCount() const {
    LockConst();
    const size_t n = pages_.size();
    UnlockConst();
    return n;
  }

  size_t BufferedBytes() const {
    LockConst();
    const size_t b = bufferedBytes_;
    UnlockConst();
    return b;
  }

  size_t PeakBytes() const {
    LockConst();
    const size_t b = peakBytes_;
    UnlockConst();
    return b;
  }

  size_t PeakCount() const {
    LockConst();
    const size_t n = peakCount_;
    UnlockConst();
    return n;
  }

 private:
  // Caller holds the lock.
  PushResult OfferLocked(ReadyPage &&page, bool &headReady) {
    headReady = false;
    if (cancelled_ || closed_ || page.index < nextIndex_ ||
        pages_.find(page.index) != pages_.end() ||
        (expected_ > 0 && page.index >= expected_)) {
      return PushResult::Rejected;
    }
    if (!CanAcceptLocked(page.data.size(), page.index))
      return PushResult::Full;
    const size_t sz = page.data.size();
    bufferedBytes_ += sz;
    if (bufferedBytes_ > peakBytes_) peakBytes_ = bufferedBytes_;
    pages_[page.index] = std::move(page);
    if (pages_.size() > peakCount_) peakCount_ = pages_.size();
    headReady = pages_.find(nextIndex_) != pages_.end();
    return PushResult::Accepted;
  }

  bool CanAcceptLocked(size_t pageBytes, int pageIndex) const {
    if (cancelled_ || closed_)
      return false;
    if (expected_ > 0 && pageIndex >= expected_)
      return false;
    // Head-of-line guarantee: ALWAYS admit the exact page the ordered writer
    // is blocked on (nextIndex_). Otherwise out-of-order future pages could
    // fill the bounded queue/budget and deadlock waiting for nextIndex_.
    if (pageIndex == nextIndex_)
      return true;
    if (pages_.size() >= maxReadyPages_)
      return false;
    if (pageBytes > maxBufferedBytes_)
      return false;
    if (bufferedBytes_ + pageBytes > maxBufferedBytes_)
      return false;
    return true;
  }

#ifdef __3DS__
  void Lock() { LightLock_Lock(&lock_); }
  void Unlock() { LightLock_Unlock(&lock_); }
  void LockConst() const { LightLock_Lock(&lock_); }
  void UnlockConst() const { LightLock_Unlock(&lock_); }
  void SignalNotEmpty() { LightEvent_Signal(&notEmpty_); }
  void SignalNotFull() { LightEvent_Signal(&notFull_); }
  mutable LightLock lock_;
  LightEvent notEmpty_;
  LightEvent notFull_;
#else
  void Lock() { mu_.lock(); }
  void Unlock() { mu_.unlock(); }
  void LockConst() const { mu_.lock(); }
  void UnlockConst() const { mu_.unlock(); }
  void SignalNotEmpty() { cvEmpty_.notify_all(); }
  void SignalNotFull() { cvFull_.notify_all(); }
  mutable std::mutex mu_;
  std::condition_variable cvEmpty_;
  std::condition_variable cvFull_;
#endif

  std::map<int, ReadyPage> pages_;
  int nextIndex_ = 0;
  int expected_ = 0;
  bool incomplete_ = false;
  int missingIndex_ = -1;
  size_t maxReadyPages_ = 1;
  size_t maxBufferedBytes_ = 4u * 1024u * 1024u;
  size_t bufferedBytes_ = 0;
  size_t peakBytes_ = 0;
  size_t peakCount_ = 0;
  bool closed_ = false;
  bool cancelled_ = false;
  std::string error_;
};

// Producer-side overflow buffer for pages that completed download while the
// ordered queue was full. Pages are only ever moved FROM here INTO the queue;
// they are never discarded on a normal path (R11 bug: heldPages.clear() at
// loop exit dropped the last page(s) and made every chapter fail).
class ChapterStaging {
 public:
  void Reset(int expectedPages, OrderedPageQueue *queue) {
    queue_ = queue;
    expected_ = std::max(0, expectedPages);
    accepted_ = 0;
    rejected_ = 0;
    held_.clear();
  }

  // Non-blocking offer. Returns true if the page is now queued or held.
  // Returns false only if the queue rejected it (cancelled/closed/duplicate).
  bool Offer(ReadyPage &&page) {
    if (!queue_)
      return false;
    const PushResult r = queue_->Offer(std::move(page));
    if (r == PushResult::Accepted) {
      ++accepted_;
      return true;
    }
    if (r == PushResult::Rejected) {
      ++rejected_;
      return false;
    }
    held_.push_back(std::move(page));
    ++accepted_;
    return true;
  }

  // Moves as many held pages as the queue accepts right now. Never drops a
  // page: queue-full pages stay held and are retried on the next call.
  size_t StageHeld() {
    size_t moved = 0;
    if (!queue_)
      return 0;
    for (size_t i = 0; i < held_.size();) {
      const PushResult r = queue_->Offer(std::move(held_[i]));
      if (r == PushResult::Accepted) {
        held_.erase(held_.begin() + (long)i);
        ++moved;
      } else if (r == PushResult::Rejected) {
        // Queue was cancelled/closed while draining; count it so the caller
        // treats the chapter as failed instead of silently losing the page.
        ++rejected_;
        held_.erase(held_.begin() + (long)i);
      } else {
        ++i;
      }
    }
    return moved;
  }

  bool HeldEmpty() const { return held_.empty(); }
  int HeldCount() const { return (int)held_.size(); }
  size_t HeldBytes() const {
    size_t b = 0;
    for (size_t i = 0; i < held_.size(); ++i)
      b += held_[i].data.size();
    return b;
  }
  int Accepted() const { return accepted_; }
  int Expected() const { return expected_; }
  int Rejected() const { return rejected_; }
  bool AllAccepted() const { return expected_ > 0 && accepted_ >= expected_; }
  int FirstHeldIndex() const { return held_.empty() ? -1 : held_.front().index; }

 private:
  OrderedPageQueue *queue_ = nullptr;
  std::vector<ReadyPage> held_;
  int expected_ = 0;
  int accepted_ = 0;
  int rejected_ = 0;
};

// Per-page event emitted by the commit session (ok or write failure).
struct PageEvent {
  int index = -1; // 0-based page index
  bool ok = true;
  const char *result = "ok"; // ok | io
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
  uint64_t crcMs = 0;         // CRC-32 time inside this AddStoredFile
  uint64_t writeMs = 0;       // fwrite wall time inside this AddStoredFile
  uint64_t procMs = 0;        // AddStoredFile wall minus crc/write (packing copy)
  uint64_t writeCalls = 0;    // fwrite calls triggered by this AddStoredFile
  uint64_t writeBytes = 0;    // bytes passed to fwrite by this AddStoredFile
  uint64_t writerWaitMs = 0;  // time the writer thread waited for this page
  uint64_t totalMs = 0;       // netWall + validate + crc + write + proc
  uint64_t ramKiB = 0;
  uint64_t ramPeakKiB = 0;
};

typedef void (*PageEventFn)(void *user, const PageEvent &ev);
typedef uint64_t (*HeapUsedKiBFn)();
typedef bool (*CancelPollFn)();
typedef void (*DiagLineFn)(void *user, const char *line);

// R11C-DOWNLOAD-FINAL: libctru threadJoin() returns the raw kernel Result.
// On 3DS a timeout returns 0x09401BFE, which is POSITIVE, so R_SUCCEEDED()
// (res >= 0) is TRUE even though the thread is still running. R11B used
// `if (R_SUCCEEDED(threadJoin(thread_, 50 ms))) break;` in Finalize(): after
// 50 ms the writer was still flushing to the SD, the loop broke early, the
// page counters were read mid-write and EVERY chapter failed with
// fail_stage=count even though written==pages==zip_entries (fail_page=-1).
// Only raw result 0 means "the thread has finished".
inline bool ThreadJoinFinished(long long rawResult) { return rawResult == 0; }
inline bool Is3dsJoinTimeoutResult(long long rawResult) {
  return (uint32_t)rawResult == 0x09401BFEu;
}

// Polls a join primitive until the thread has REALLY finished. A timeout (or
// any non-zero raw result) never counts as completion. pollCancel() is called
// between waits so the UI can still cancel; cancelling the queue lets the
// writer thread exit, but Finalize never reads counters or closes the writer
// while the thread is alive. maxAttempts > 0 exists only for host tests.
template <class JoinOnceFn>
inline bool JoinThreadUntilFinished(JoinOnceFn joinOnce, bool *cancelled,
                                    CancelPollFn pollCancel,
                                    OrderedPageQueue *queue,
                                    int maxAttempts = 0) {
  int attempts = 0;
  for (;;) {
    const long long raw = joinOnce();
    if (ThreadJoinFinished(raw))
      return true;
    if (cancelled && pollCancel && !*cancelled && pollCancel()) {
      *cancelled = true;
      if (queue) queue->Cancel("cancelled");
    }
    ++attempts;
    if (maxAttempts > 0 && attempts >= maxAttempts)
      return false;
    SleepMs(1);
  }
}

// Owns the writer + ordered queue + staging + optional writer thread for one
// chapter. The caller (downloadChapterPipeline) remains responsible for the
// HTTP/curl multi loop, image validation and final publish/rename.
class ChapterCommitSession {
 public:
  enum FailStage {
    kOk = 0,
    kOpen = 1,
    kOffer = 2,
    kWrite = 3,
    kDrain = 4,
    kCount = 5,
    kFinish = 6
  };

  struct Config {
    int expectedPages = 0;
    size_t writeBufferBytes = 256u * 1024u;
    size_t maxReadyPages = 2;
    size_t maxBufferedBytes = 12u * 1024u * 1024u;
    bool useWriterThread = false;
    size_t threadStackBytes = 128u * 1024u;
    int threadPriority = 0x30;
    int threadAffinity = -1;
    fast_cbz::Writer *externalWriter = nullptr;
    fast_cbz::ClockMsFn clockMs = nullptr;
    PageEventFn onPage = nullptr;
    void *pageUser = nullptr;
    HeapUsedKiBFn heapUsedKiB = nullptr;
    // Optional per-condition diagnostic sink (used for fail_stage=count logs).
    DiagLineFn diagLine = nullptr;
    void *diagUser = nullptr;
  };

  struct Result {
    bool ok = false;
    bool cancelled = false;
    int failStageId = 0;
    const char *failStage = "ok";
    int failErrno = 0;
    int failPage = -1;
    int writtenPages = 0;
    uint64_t writtenPayloadBytes = 0;
    uint64_t writerWaitMs = 0;
    uint64_t drainWaitMs = 0;
    fast_cbz::Stats stats;
    std::string writeError;
    std::string writeSubStage;
    // One line per condition that can produce fail_stage=count, plus a full
    // counter/state snapshot. Always filled after Finalize's count check.
    std::string countDiag;
    int countCheckCommitted = -1;
    int countCheckAccepted = -1;
    int countCheckNextIndex = -1;
    int countCheckExpected = -1;
    int countCheckHeld = -1;
    int countCheckRejected = -1;
    bool countCheckIncomplete = false;
    int countCheckMissingIndex = -1;
    bool writerThreadJoined = false;
  };

  ChapterCommitSession() { expected_ = 0; }
  ~ChapterCommitSession() { Abort(); }

  ChapterCommitSession(const ChapterCommitSession &) = delete;
  ChapterCommitSession &operator=(const ChapterCommitSession &) = delete;

  static const char *FailStageName(int id) {
    switch (id) {
      case kOpen: return "open";
      case kOffer: return "offer";
      case kWrite: return "write";
      case kDrain: return "drain";
      case kCount: return "count";
      case kFinish: return "finish";
      default: return "ok";
    }
  }

  bool Begin(const std::string &path, const Config &cfg) {
    Abort();
    cfg_ = cfg;
    expected_ = std::max(0, cfg.expectedPages);
    have_.assign((size_t)expected_, 0);
    accepted_ = 0;
    committed_.store(0, std::memory_order_relaxed);
    committedBytes_.store(0, std::memory_order_relaxed);
    writerFailed_.store(false, std::memory_order_relaxed);
    failStage_.store(kOk, std::memory_order_relaxed);
    failErrno_.store(0, std::memory_order_relaxed);
    peakRamKiB_.store(0, std::memory_order_relaxed);
    writerWaitMs_ = 0;
    drainWaitMs_ = 0;
    threadStarted_ = false;
    writer_ = cfg.externalWriter ? cfg.externalWriter : &internalWriter_;
    writer_->SetBufferSize(cfg.writeBufferBytes);
    writer_->SetClock(cfg.clockMs);
    queue_.Reset(cfg.maxReadyPages, cfg.maxBufferedBytes);
    queue_.SetExpected(expected_);
    staging_.Reset(expected_, &queue_);
    if (!writer_->Open(path)) {
      failStage_.store(kOpen, std::memory_order_release);
      failErrno_.store(writer_->LastErrno(), std::memory_order_relaxed);
      writerFailed_.store(true, std::memory_order_release);
      writer_ = nullptr;
      return false;
    }
    if (cfg.useWriterThread) {
#ifdef __3DS__
      thread_ = threadCreate(&ChapterCommitSession::ThreadEntry, this,
                             cfg.threadStackBytes, cfg.threadPriority,
                             cfg.threadAffinity, false);
      if (!thread_)
        cfg_.useWriterThread = false;
      else
        threadStarted_ = true;
#else
      thread_ = std::thread(&ChapterCommitSession::WriterLoop, this);
      threadStarted_ = true;
#endif
    }
    open_ = true;
    return true;
  }

  // Non-blocking offer from the producer (main) thread.
  bool OfferPage(ReadyPage &&page) {
    if (!open_ || !writer_)
      return false;
    const int idx = page.index;
    if (idx < 0 || idx >= expected_ || have_[(size_t)idx])
      return false;
    if (!staging_.Offer(std::move(page))) {
      failStage_.store(kOffer, std::memory_order_release);
      writerFailed_.store(true, std::memory_order_release);
      return false;
    }
    have_[(size_t)idx] = 1;
    ++accepted_;
    SamplePeakRam();
    return true;
  }

  // Main-loop housekeeping: stage held pages and, without a writer thread,
  // commit queued pages inline.
  void Poll() {
    if (!open_)
      return;
    staging_.StageHeld();
    if (!cfg_.useWriterThread)
      commitInline();
  }

  // Drain all held pages, close the queue, join the writer thread, verify that
  // every expected page was committed and finalize the ZIP (flush/fsync/close).
  // Blocking; calls pollCancel() periodically so the UI can cancel.
  Result Finalize(CancelPollFn pollCancel) {
    Result res;
    if (!open_ || !writer_) {
      res.failStageId = kOpen;
      res.failStage = FailStageName(kOpen);
      return res;
    }
    if (accepted_ != expected_) {
      failStage_.store(kCount, std::memory_order_release);
      writerFailed_.store(true, std::memory_order_release);
    }

    bool cancelled = false;
    const uint64_t td0 = ClockNow();
    for (;;) {
      if (writerFailed_.load(std::memory_order_acquire) || staging_.Rejected() > 0)
        break;
      staging_.StageHeld();
      if (!cfg_.useWriterThread)
        commitInline();
      const bool allStaged = staging_.HeldEmpty() && staging_.AllAccepted();
      if (allStaged) {
        if (cfg_.useWriterThread)
          break; // close queue and let the writer thread drain the rest
        if (queue_.ReadyCount() == 0 || queue_.IsCancelled())
          break;
      }
      if (pollCancel && pollCancel()) {
        cancelled = true;
        queue_.Cancel("cancelled");
        break;
      }
      SleepMs(5);
    }
    drainWaitMs_ = ClockNow() - td0;

    if (!cancelled) {
      if (writerFailed_.load(std::memory_order_acquire))
        queue_.Cancel("failed");
      else
        queue_.Close();
    } else {
      queue_.Cancel("cancelled");
    }

#ifdef __3DS__
    if (threadStarted_ && thread_) {
      // R11C P0: threadJoin() returns the raw kernel Result. A 50 ms timeout
      // is 0x09401BFE (positive!), so R_SUCCEEDED() wrongly reported
      // "finished" while the writer was still flushing to the SD. Wait for
      // the REAL termination of the writer thread before reading counters.
      JoinThreadUntilFinished(
          [this]() -> long long { return (long long)threadJoin(thread_, 50000000ULL); },
          &cancelled, pollCancel, &queue_);
      threadFree(thread_);
      thread_ = nullptr;
      threadStarted_ = false;
    }
#else
    if (threadStarted_) {
      if (!cancelled && pollCancel && pollCancel()) {
        cancelled = true;
        queue_.Cancel("cancelled");
      }
      thread_.join();
      threadStarted_ = false;
    }
#endif

    // R11C P0: complete snapshot after the writer really stopped. One log line
    // is emitted for every condition that can produce fail_stage=count, plus a
    // state line with every internal counter. Integrity checks are kept.
    const bool wf = writerFailed_.load(std::memory_order_acquire);
    const int committed = committed_.load(std::memory_order_acquire);
    const int qNext = queue_.NextIndex();
    const int qExpected = queue_.ExpectedCount();
    const bool qIncomplete = queue_.Incomplete();
    const int qMissing = queue_.MissingIndex();
    const bool qCancelled = queue_.IsCancelled();
    const bool qClosed = queue_.IsClosed();
    const int heldCount = staging_.HeldCount();
    const size_t heldBytes = staging_.HeldBytes();
    const int rejectedCount = staging_.Rejected();
    const size_t readyCount = queue_.ReadyCount();
    const size_t bufferedBytes = queue_.BufferedBytes();
    int haveCount = 0;
    for (size_t hi = 0; hi < have_.size(); ++hi)
      if (have_[hi]) ++haveCount;
    const bool acceptedMismatch = accepted_ != expected_;
    const bool committedMismatch = committed != expected_;
    const bool nextMismatch = qNext != expected_;
    const bool notStaged = heldCount > 0 || rejectedCount > 0 || acceptedMismatch;
    const bool countMismatch = committedMismatch || qIncomplete || nextMismatch;
    const fast_cbz::Stats snapStats = writer_->GetStats();

    std::string diag;
    auto emitDiag = [&](const std::string &line) {
      diag += line;
      diag += '\n';
      if (cfg_.diagLine) cfg_.diagLine(cfg_.diagUser, line.c_str());
    };
    auto flag = [](bool b) { return b ? 1 : 0; };
    {
      char ln[640];
      std::snprintf(ln, sizeof(ln),
        "cond=accepted_mismatch active=%d accepted=%d expected=%d have_pages=%d writer_failed=%d fail_stage=%s",
        flag(acceptedMismatch), accepted_, expected_, haveCount, flag(wf), FailStageNameNow());
      emitDiag(ln);
      std::snprintf(ln, sizeof(ln),
        "cond=committed_mismatch active=%d committed=%d expected=%d",
        flag(committedMismatch), committed, expected_);
      emitDiag(ln);
      std::snprintf(ln, sizeof(ln),
        "cond=queue_incomplete active=%d incomplete=%d missing_index=%d next_index=%d queue_expected=%d",
        flag(qIncomplete), flag(qIncomplete), qMissing, qNext, qExpected);
      emitDiag(ln);
      std::snprintf(ln, sizeof(ln),
        "cond=queue_next_index active=%d next_index=%d expected=%d queue_expected=%d",
        flag(nextMismatch), qNext, expected_, qExpected);
      emitDiag(ln);
      std::snprintf(ln, sizeof(ln),
        "state committed=%d expected=%d accepted=%d have_pages=%d held=%d held_bytes=%llu rejected=%d "
        "ready=%llu buffered_bytes=%llu next_index=%d queue_expected=%d incomplete=%d missing_index=%d "
        "cancelled=%d closed=%d writer_failed=%d writer_thread=%d joined=1 "
        "zip_entries=%u zip_payload=%llu zip_bytes=%llu w_calls=%u w_bytes=%llu seeks=%u "
        "writer_stage=%s fail_stage=%s",
        committed, expected_, accepted_, haveCount, heldCount,
        (unsigned long long)heldBytes, rejectedCount, (unsigned long long)readyCount,
        (unsigned long long)bufferedBytes, qNext, qExpected, flag(qIncomplete), qMissing,
        flag(qCancelled), flag(qClosed), flag(wf), flag(cfg_.useWriterThread),
        (unsigned)snapStats.entries, (unsigned long long)snapStats.payloadBytes,
        (unsigned long long)snapStats.bytesWritten, (unsigned)snapStats.writeCalls,
        (unsigned long long)snapStats.writeBytes, (unsigned)snapStats.seeks,
        writer_->LastErrorStage().empty() ? "none" : writer_->LastErrorStage().c_str(),
        FailStageNameNow());
      emitDiag(ln);
    }

    if (cancelled) {
      writer_->Abort();
      res.cancelled = true;
      res.ok = false;
      res.failStageId = kOk;
      res.failStage = "cancelled";
    } else if (wf) {
      const int sid = failStage_.load(std::memory_order_acquire);
      res.failStageId = sid;
      res.failStage = FailStageName(sid);
      res.failErrno = failErrno_.load(std::memory_order_relaxed);
      res.failPage = FirstMissingPage();
      res.writeError = writer_->LastError();
      res.writeSubStage = writer_->LastErrorStage();
      writer_->Abort();
    } else if (notStaged) {
      res.failStageId = kDrain;
      res.failStage = FailStageName(kDrain);
      res.failPage = FirstMissingPage();
      writer_->Abort();
    } else if (countMismatch) {
      res.failStageId = kCount;
      res.failStage = FailStageName(kCount);
      res.failPage = qIncomplete ? qMissing : FirstMissingPage();
      writer_->Abort();
    } else if (!writer_->Finish(true)) {
      res.failStageId = kFinish;
      res.failStage = FailStageName(kFinish);
      res.failErrno = writer_->LastErrno();
      res.writeError = writer_->LastError();
      res.writeSubStage = writer_->LastErrorStage();
    } else {
      res.ok = true;
    }
    {
      char ln[256];
      std::snprintf(ln, sizeof(ln),
        "event=count_eval result=%s committed=%d expected=%d accepted=%d next_index=%d incomplete=%d fail_page=%d",
        res.failStage ? res.failStage : "ok", committed, expected_, accepted_, qNext,
        flag(qIncomplete), res.failPage);
      emitDiag(ln);
    }
    res.countDiag = diag;
    res.countCheckCommitted = committed;
    res.countCheckAccepted = accepted_;
    res.countCheckNextIndex = qNext;
    res.countCheckExpected = expected_;
    res.countCheckHeld = heldCount;
    res.countCheckRejected = rejectedCount;
    res.countCheckIncomplete = qIncomplete;
    res.countCheckMissingIndex = qMissing;
    res.writerThreadJoined = true;

    const fast_cbz::Stats st = writer_->GetStats();
    res.stats = st;
    res.writtenPages = committed_.load(std::memory_order_acquire);
    res.writtenPayloadBytes = committedBytes_.load(std::memory_order_relaxed);
    res.writerWaitMs = writerWaitMs_;
    res.drainWaitMs = drainWaitMs_;
    writer_ = nullptr;
    open_ = false;
    return res;
  }

  void Abort() {
    if (!open_ && !threadStarted_ && !writer_)
      return;
    queue_.Cancel("abort");
#ifdef __3DS__
    if (threadStarted_ && thread_) {
      for (;;) {
        const long long raw = (long long)threadJoin(thread_, UINT64_MAX);
        if (ThreadJoinFinished(raw))
          break;
        svcSleepThread(1000000LL);
      }
      threadFree(thread_);
      thread_ = nullptr;
      threadStarted_ = false;
    }
#else
    if (threadStarted_) {
      thread_.join();
      threadStarted_ = false;
    }
#endif
    if (writer_)
      writer_->Abort();
    writer_ = nullptr;
    open_ = false;
  }

  int ExpectedPages() const { return expected_; }
  int AcceptedPages() const { return accepted_; }
  int CommittedPages() const { return committed_.load(std::memory_order_acquire); }
  uint64_t CommittedBytes() const { return committedBytes_.load(std::memory_order_relaxed); }
  uint64_t PeakRamKiB() const { return peakRamKiB_.load(std::memory_order_relaxed); }
  bool WriterFailed() const { return writerFailed_.load(std::memory_order_acquire); }
  const char *FailStageNameNow() const {
    return FailStageName(failStage_.load(std::memory_order_acquire));
  }
  int FailErrnoNow() const { return failErrno_.load(std::memory_order_relaxed); }
  bool HeldEmpty() const { return staging_.HeldEmpty(); }
  int HeldCount() const { return staging_.HeldCount(); }
  size_t HeldBytes() const { return staging_.HeldBytes(); }
  int RejectedCount() const { return staging_.Rejected(); }
  bool IsOpen() const { return open_; }
  bool UsesWriterThread() const { return cfg_.useWriterThread; }
  OrderedPageQueue &Queue() { return queue_; }
  const OrderedPageQueue &Queue() const { return queue_; }

  int FirstMissingPage() const {
    for (int i = 0; i < expected_; ++i) {
      if (i >= (int)have_.size() || !have_[(size_t)i])
        return i;
    }
    return -1;
  }

 private:
  uint64_t ClockNow() const { return cfg_.clockMs ? cfg_.clockMs() : 0; }

  void SamplePeakRam() {
    if (!cfg_.heapUsedKiB)
      return;
    const uint64_t now = cfg_.heapUsedKiB();
    uint64_t cur = peakRamKiB_.load(std::memory_order_relaxed);
    while (now > cur &&
           !peakRamKiB_.compare_exchange_weak(cur, now, std::memory_order_relaxed)) {
    }
  }

  void commitInline() {
    ReadyPage p;
    while (!queue_.IsCancelled() && queue_.TryPop(p)) {
      if (!WriteOne(p, 0)) {
        std::string().swap(p.data);
        break;
      }
      std::string().swap(p.data);
    }
  }

  bool WriteOne(const ReadyPage &p, uint64_t waitMs) {
    fast_cbz::Writer &w = *writer_;
    const fast_cbz::Stats before = w.GetStats();
    const uint64_t t0 = cfg_.clockMs ? cfg_.clockMs() : 0;
    const uint64_t ramBefore = cfg_.heapUsedKiB ? cfg_.heapUsedKiB() : 0;
    uint64_t peak = peakRamKiB_.load(std::memory_order_relaxed);
    if (ramBefore > peak) {
      peakRamKiB_.store(ramBefore, std::memory_order_relaxed);
      peak = ramBefore;
    }
    const bool added = w.AddStoredFile(
        p.entryName.c_str(),
        reinterpret_cast<const uint8_t *>(p.data.data()),
        p.data.size());
    const uint64_t t1 = cfg_.clockMs ? cfg_.clockMs() : 0;
    const fast_cbz::Stats after = w.GetStats();
    const uint64_t crcDelta = after.crcMs - before.crcMs;
    const uint64_t writeDelta = after.writeMs - before.writeMs;
    const uint64_t callsDelta = (uint64_t)(after.writeCalls - before.writeCalls);
    const uint64_t bytesDelta = after.writeBytes - before.writeBytes;
    const uint64_t wall = (t1 > t0) ? (t1 - t0) : 0;
    const uint64_t accounted = crcDelta + writeDelta;
    const uint64_t procDelta = (wall > accounted) ? (wall - accounted) : 0;

    if (cfg_.onPage) {
      PageEvent ev;
      ev.index = p.index;
      ev.ok = added;
      ev.result = added ? "ok" : "io";
      ev.httpStatus = p.httpStatus;
      ev.curlCode = p.curlCode;
      ev.bytes = p.data.size();
      ev.reusedConn = p.reusedConn;
      ev.activeConns = p.activeConns;
      ev.retries = p.retries;
      ev.dnsMs = p.dnsMs;
      ev.connMs = p.connMs;
      ev.tlsMs = p.tlsMs;
      ev.ttfbMs = p.ttfbMs;
      ev.xferMs = p.xferMs;
      ev.netWallMs = p.netWallMs;
      ev.gapMs = p.gapMs;
      ev.validateMs = p.validateMs;
      ev.crcMs = crcDelta;
      ev.writeMs = writeDelta;
      ev.procMs = procDelta;
      ev.writeCalls = callsDelta;
      ev.writeBytes = bytesDelta;
      ev.writerWaitMs = waitMs;
      ev.totalMs = p.netWallMs + p.validateMs + crcDelta + writeDelta + procDelta;
      ev.ramKiB = ramBefore;
      ev.ramPeakKiB = peak;
      cfg_.onPage(cfg_.pageUser, ev);
    }

    if (!added) {
      failErrno_.store(w.LastErrno(), std::memory_order_relaxed);
      failStage_.store(kWrite, std::memory_order_release);
      writerFailed_.store(true, std::memory_order_release);
      queue_.Cancel("write failed");
      return false;
    }
    committed_.fetch_add(1, std::memory_order_release);
    committedBytes_.fetch_add((uint64_t)p.data.size(), std::memory_order_relaxed);
    return true;
  }

  void WriterLoop() {
    ReadyPage page;
    for (;;) {
      const uint64_t w0 = cfg_.clockMs ? cfg_.clockMs() : 0;
      const bool got = queue_.PopWait(page);
      const uint64_t w1 = cfg_.clockMs ? cfg_.clockMs() : 0;
      const uint64_t waitMs = (w1 > w0) ? (w1 - w0) : 0;
      writerWaitMs_ += waitMs;
      if (!got)
        break;
      const bool ok = WriteOne(page, waitMs);
      std::string().swap(page.data);
      if (!ok)
        break;
    }
  }

#ifdef __3DS__
  static void ThreadEntry(void *arg) {
    static_cast<ChapterCommitSession *>(arg)->WriterLoop();
  }
  Thread thread_ = nullptr;
#else
  std::thread thread_;
#endif

  fast_cbz::Writer internalWriter_;
  fast_cbz::Writer *writer_ = nullptr;
  Config cfg_;
  int expected_ = 0;
  int accepted_ = 0;
  std::vector<uint8_t> have_;
  OrderedPageQueue queue_{1, 4u * 1024u * 1024u};
  ChapterStaging staging_;
  std::atomic<int> committed_{0};
  std::atomic<uint64_t> committedBytes_{0};
  std::atomic<bool> writerFailed_{false};
  std::atomic<int> failStage_{kOk};
  std::atomic<int> failErrno_{0};
  std::atomic<uint64_t> peakRamKiB_{0};
  uint64_t writerWaitMs_ = 0;
  uint64_t drainWaitMs_ = 0;
  bool open_ = false;
  bool threadStarted_ = false;
};

// Pure archive layout validation shared by the device pipeline and host tests.
// zipEntryCount/zipPayloadSum come from re-opening the finished file with the
// real ZIP reader (pass -1 when only the writer statistics are available).
struct IntegrityResult {
  bool ok = false;
  const char *reason = "unknown";
};

inline IntegrityResult CheckArchiveIntegrity(uint64_t fileSize,
                                             uint64_t expectedArchiveBytes,
                                             uint32_t writerEntries,
                                             uint64_t writerPayloadBytes,
                                             int expectedPages,
                                             uint64_t expectedPayloadBytes,
                                             int zipEntryCount,
                                             uint64_t zipPayloadSum) {
  IntegrityResult r;
  if (fileSize < 22) {
    r.reason = "file_too_small";
    return r;
  }
  if (expectedArchiveBytes == 0 || fileSize != expectedArchiveBytes) {
    r.reason = "size_mismatch";
    return r;
  }
  if ((int)writerEntries != expectedPages) {
    r.reason = "writer_entry_count";
    return r;
  }
  if (writerPayloadBytes != expectedPayloadBytes) {
    r.reason = "writer_payload_bytes";
    return r;
  }
  if (zipEntryCount >= 0) {
    if (zipEntryCount != expectedPages) {
      r.reason = "zip_entry_count";
      return r;
    }
    if (zipPayloadSum != expectedPayloadBytes) {
      r.reason = "zip_payload_bytes";
      return r;
    }
  }
  r.ok = true;
  r.reason = "ok";
  return r;
}

} // namespace download_pipeline
