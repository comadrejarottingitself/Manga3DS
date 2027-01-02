// Manga3DS R08F-FINAL single deferred persistence writer.
// One low-priority worker thread executes pure file-write jobs in FIFO order:
// return bookmark/progress first, then reconstructible page-index cache jobs.
// The worker never touches main-thread containers; it only receives snapshot
// strings/vectors and returns the committed progress snapshot by move. Main drains before reads/writes
// that must observe the new data and before shutdown/suspend.
#pragma once

#include <cstdint>
#include <deque>
#include <iterator>
#include <string>
#include <utility>
#include <vector>
#ifdef __3DS__
#include <3ds.h>
#endif

namespace manga_persist {

struct FileOp {
  std::string path;
  std::string text;
};

enum class Kind : int { Return = 0, Index = 1 };

struct Job {
  uint64_t id = 0;
  Kind kind = Kind::Return;
  bool hasBookmark = false;
  bool hasProgress = false;
  FileOp bookmark;
  FileOp progress;
  std::string idxKey;
  std::string parent;
  std::string chapter;
  std::vector<std::string> urls;
};

struct Result {
  uint64_t id = 0;
  Kind kind = Kind::Return;
  bool ok = false;
  bool ok0 = true, ok1 = true;
  bool retried0 = false, retried1 = false;
  uint64_t ms0 = 0, ms1 = 0;
  std::string idxKey;
  // Ownership of exactly the bytes acknowledged by the progress executor.
  // Failed writes never carry a successful snapshot back to the main thread.
  std::string progressText;
  bool trimCleared = false;
};

class Writer {
 public:
  typedef bool (*Executor)(const Job &, Result &);

  Writer() { LightLock_Init(&lock_); }

  void setExecutor(Executor fn) {
    Lock g(&lock_);
    exec_ = fn;
  }

  uint64_t submitReturn(Job j) {
    bool sync = false;
    {
      Lock g(&lock_);
      j.id = ++seq_;
      if (!ensureThreadLocked()) sync = true;
      else {
        jobs_.push_back(std::move(j));
        return seq_;
      }
    }
    return runSync(j);
  }

  uint64_t submitIndex(const std::string &idxKey, const std::string &parent,
                       const std::string &chapter,
                       std::vector<std::string> urls) {
    Lock g(&lock_);
    for (size_t i = 0; i < jobs_.size(); ++i) {
      if (jobs_[i].kind != Kind::Index) continue;
      Job &j = jobs_[i];
      j.idxKey = idxKey;
      j.parent = parent;
      j.chapter = chapter;
      j.urls = std::move(urls);
      return j.id;
    }
    // Page-URL indexes are reconstructible cache only. On memory-pressure
    // thread creation failure do not run SD comparison/write on reader UI.
    // Return jobs retain their synchronous durable fallback above.
    if (!ensureThreadLocked()) return 0;
    Job j;
    j.kind = Kind::Index;
    j.id = ++seq_;
    j.idxKey = idxKey;
    j.parent = parent;
    j.chapter = chapter;
    j.urls = std::move(urls);
    jobs_.push_back(std::move(j));
    return seq_;
  }

  void poll(std::vector<Result> &out) {
    Lock g(&lock_);
    appendDoneLocked(out);
  }

  // Wait until no Return job is queued or active; completed results are moved
  // to `out` for the main thread to process.
  void drainReturn(std::vector<Result> &out) {
    for (;;) {
      bool done = false;
      {
        Lock g(&lock_);
        if (!returnPendingLocked()) {
          appendDoneLocked(out);
          done = true;
        }
      }
      if (done) return;
      svcSleepThread(1000000LL);
    }
  }

  // Wait until no job is queued or active. If discardIndex is true, queued
  // index snapshots are dropped first (the cache is reconstructible); an
  // already active write is allowed to finish.
  void drainAll(std::vector<Result> &out, bool discardIndex) {
    for (;;) {
      bool done = false;
      {
        Lock g(&lock_);
        if (discardIndex) removeQueuedIndexLocked();
        if (!hasActive_ && jobs_.empty()) {
          appendDoneLocked(out);
          done = true;
        }
      }
      if (done) return;
      svcSleepThread(1000000LL);
    }
  }

  void discardQueuedIndex() {
    Lock g(&lock_);
    removeQueuedIndexLocked();
  }

  // Drain return jobs, discard queued index jobs, then stop and join the
  // worker. Safe to call repeatedly; the worker restarts lazily on submit.
  void shutdown(std::vector<Result> &out) {
    for (;;) {
      Thread joinThread = nullptr;
      {
        Lock g(&lock_);
        removeQueuedIndexLocked();
        if (!hasActive_ && jobs_.empty()) {
          appendDoneLocked(out);
          joinThread = thread_;
          thread_ = nullptr;
          stop_ = true;
          if (!joinThread) return;
        }
      }
      if (joinThread) {
        while (threadJoin(joinThread, UINT64_MAX) != 0)
          svcSleepThread(1000000LL);
        threadFree(joinThread);
        return;
      }
      svcSleepThread(1000000LL);
    }
  }

 private:
  struct Lock {
    LightLock *l;
    explicit Lock(LightLock *v) : l(v) { LightLock_Lock(l); }
    ~Lock() { LightLock_Unlock(l); }
    Lock(const Lock &) = delete;
    Lock &operator=(const Lock &) = delete;
  };

  static void threadEntry(void *arg) { static_cast<Writer *>(arg)->run(); }

  bool ensureThreadLocked() {
    if (syncOnly_) return false;
    if (thread_) return true;
    stop_ = false;
    s32 prio = 0;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    thread_ = threadCreate(threadEntry, this, 64u * 1024u, prio + 1, -1, false);
    if (!thread_) {
      syncOnly_ = true;
      return false;
    }
    return true;
  }

  bool returnPendingLocked() const {
    if (hasActive_ && activeKind_ == Kind::Return) return true;
    for (size_t i = 0; i < jobs_.size(); ++i)
      if (jobs_[i].kind == Kind::Return) return true;
    return false;
  }

  void removeQueuedIndexLocked() {
    for (std::deque<Job>::iterator it = jobs_.begin(); it != jobs_.end();) {
      if (it->kind == Kind::Index) it = jobs_.erase(it);
      else ++it;
    }
  }

  void appendDoneLocked(std::vector<Result> &out) {
    if (done_.empty()) return;
    out.insert(out.end(), std::make_move_iterator(done_.begin()),
               std::make_move_iterator(done_.end()));
    done_.clear();
  }

  static void execute(Job &job, Result &r, Executor ex) {
    // A missing/failing executor must explicitly acknowledge progress.
    // Bookmark failure does not invalidate a separately successful progress
    // write. Keep ownership of the exact snapshot, never reserialize RAM here.
    if (job.hasProgress) r.ok1 = false;
    r.ok = ex ? ex(job, r) : false;
    if (job.kind == Kind::Return && job.hasProgress && r.ok1)
      r.progressText = std::move(job.progress.text);
  }

  uint64_t runSync(Job &job) {
    Result r;
    r.id = job.id;
    r.kind = job.kind;
    r.idxKey = job.idxKey;
    Executor ex = nullptr;
    {
      Lock g(&lock_);
      ex = exec_;
    }
    execute(job, r, ex);
    {
      Lock g(&lock_);
      done_.push_back(std::move(r));
    }
    return job.id;
  }

  void run() {
    for (;;) {
      Job job;
      bool have = false;
      bool stop = false;
      Executor ex = nullptr;
      {
        Lock g(&lock_);
        if (stop_ && jobs_.empty()) stop = true;
        else if (!jobs_.empty()) {
          job = std::move(jobs_.front());
          jobs_.pop_front();
          activeKind_ = job.kind;
          hasActive_ = true;
          ex = exec_;
          have = true;
        }
      }
      if (stop) break;
      if (have) {
        Result r;
        r.id = job.id;
        r.kind = job.kind;
        r.idxKey = job.idxKey;
        execute(job, r, ex);
        {
          Lock g(&lock_);
          hasActive_ = false;
          done_.push_back(std::move(r));
        }
        continue;
      }
      svcSleepThread(2000000LL);
    }
  }

  LightLock lock_;
  std::deque<Job> jobs_;
  std::vector<Result> done_;
  Executor exec_ = nullptr;
  Thread thread_ = nullptr;
  uint64_t seq_ = 0;
  bool hasActive_ = false;
  Kind activeKind_ = Kind::Return;
  bool stop_ = false;
  bool syncOnly_ = false;
};

}  // namespace manga_persist
