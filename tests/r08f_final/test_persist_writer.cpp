// R08F-FINAL deferred persistence writer tests (ASan/UBSan and TSan).
// Compiled with -D__3DS__ -Itests/audit23 so the host 3ds.h stubs provide
// LightLock, threadCreate/threadJoin/threadFree and svcSleepThread.
#include "manga_persist_writer.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using manga_persist::Job;
using manga_persist::Kind;
using manga_persist::Writer;

namespace {
std::mutex g_mu;
std::vector<std::string> g_order;
std::atomic<int> g_returnStarted{0};
std::atomic<int> g_returnFinished{0};
std::atomic<int> g_indexStarted{0};
std::atomic<int> g_indexFinished{0};
std::atomic<bool> g_releaseReturn{false};
std::atomic<bool> g_releaseIndex{false};
std::atomic<bool> g_gateReturn{false};
std::atomic<bool> g_gateIndex{false};
std::atomic<int> g_indexExecutions{0};

void resetGlobals() {
  std::lock_guard<std::mutex> l(g_mu);
  g_order.clear();
  g_returnStarted = 0;
  g_returnFinished = 0;
  g_indexStarted = 0;
  g_indexFinished = 0;
  g_indexExecutions = 0;
  g_releaseReturn = false;
  g_releaseIndex = false;
  g_gateReturn = false;
  g_gateIndex = false;
}

bool executor(const Job &job, manga_persist::Result &res) {
  if (job.kind == Kind::Return) {
    g_returnStarted.fetch_add(1);
    while (g_gateReturn.load() && !g_releaseReturn.load())
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    {
      std::lock_guard<std::mutex> l(g_mu);
      g_order.push_back("R" + std::to_string(job.id));
    }
    res.ok = true;
    res.ok0 = true;
    res.ok1 = true;
    res.ms0 = 7;
    res.ms1 = 11;
    g_returnFinished.fetch_add(1);
    return true;
  }
  if (job.kind == Kind::Index) {
    g_indexStarted.fetch_add(1);
    while (g_gateIndex.load() && !g_releaseIndex.load())
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    g_indexExecutions.fetch_add(1);
    {
      std::lock_guard<std::mutex> l(g_mu);
      g_order.push_back("I:" + job.chapter);
    }
    res.ok = true;
    g_indexFinished.fetch_add(1);
    return true;
  }
  return false;
}

Job returnJob() {
  Job j;
  j.kind = Kind::Return;
  j.hasBookmark = true;
  j.bookmark.path = "/tmp/bookmark";
  j.bookmark.text = "x\n";
  return j;
}

void waitUntil(const std::atomic<int> &flag, int value) {
  for (int i = 0; i < 5000 && flag.load() < value; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
}
}  // namespace

int main() {
  // 1. FIFO ordering and queued-index coalescing while a return job is active.
  {
    resetGlobals();
    g_gateReturn = true;
    Writer w;
    w.setExecutor(executor);
    w.submitReturn(returnJob());
    waitUntil(g_returnStarted, 1);
    w.submitIndex("k1", "p", "chapter1", {"https://a/1"});
    w.submitIndex("k1", "p", "chapter2", {"https://a/2"});
    g_releaseReturn = true;
    std::vector<manga_persist::Result> out;
    w.drainAll(out, false);
    if (out.size() != 2) {
      std::printf("FAIL expected 2 results, got %zu\n", out.size());
      return 1;
    }
    if (out[0].kind != Kind::Return || out[1].kind != Kind::Index) {
      std::printf("FAIL FIFO order not preserved\n");
      return 1;
    }
    if (out[1].idxKey != "k1") {
      std::printf("FAIL index result key missing\n");
      return 1;
    }
    std::lock_guard<std::mutex> l(g_mu);
    if (g_order.size() != 2 || g_order[0].rfind("R", 0) != 0 ||
        g_order[1] != "I:chapter2") {
      std::printf("FAIL coalescing/order: %s\n",
                  g_order.size() > 1 ? g_order[1].c_str() : "?");
      return 1;
    }
    w.shutdown(out);
  }
  std::printf("PASS writer FIFO ordering and queued index coalescing\n");

  // 2. drainReturn waits for the return job only, not for an active index job.
  {
    resetGlobals();
    g_gateIndex = true;
    Writer w;
    w.setExecutor(executor);
    w.submitReturn(returnJob());
    w.submitIndex("k", "p", "idx", {"https://a/1"});
    waitUntil(g_indexStarted, 1);
    std::vector<manga_persist::Result> out;
    const auto t0 = std::chrono::steady_clock::now();
    w.drainReturn(out);
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - t0)
                             .count();
    if (out.size() != 1 || out[0].kind != Kind::Return) {
      std::printf("FAIL drainReturn result\n");
      return 1;
    }
    if (elapsed > 500 || g_indexFinished.load() != 0) {
      std::printf("FAIL drainReturn waited for active index (elapsed=%lld)\n",
                  (long long)elapsed);
      return 1;
    }
    g_releaseIndex = true;
    out.clear();
    w.drainAll(out, false);
    if (out.size() != 1 || out[0].kind != Kind::Index) {
      std::printf("FAIL drainAll index result\n");
      return 1;
    }
    w.shutdown(out);
  }
  std::printf("PASS drainReturn ignores active index job; drainAll completes it\n");

  // 3. shutdown drains return jobs, discards queued index, joins, and the
  //    writer restarts lazily on the next submit.
  {
    resetGlobals();
    g_gateReturn = true;
    Writer w;
    w.setExecutor(executor);
    const unsigned beforeJoin = hostJoinCount;
    w.submitReturn(returnJob());
    waitUntil(g_returnStarted, 1);
    w.submitIndex("k", "p", "discarded", {"https://a/1"});
    std::thread releaser([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(30));
      g_releaseReturn = true;
    });
    std::vector<manga_persist::Result> out;
    w.shutdown(out);
    releaser.join();
    if (g_indexExecutions.load() != 0) {
      std::printf("FAIL queued index was not discarded on shutdown\n");
      return 1;
    }
    if (out.size() != 1 || out[0].kind != Kind::Return || !out[0].ok) {
      std::printf("FAIL shutdown did not drain return job\n");
      return 1;
    }
    if (hostJoinCount == beforeJoin) {
      std::printf("FAIL shutdown did not join worker thread\n");
      return 1;
    }
    // Lazy restart after shutdown.
    g_gateReturn = false;
    g_releaseReturn = false;
    std::vector<manga_persist::Result> out2;
    w.submitReturn(returnJob());
    w.drainAll(out2, false);
    if (out2.size() != 1 || out2[0].kind != Kind::Return) {
      std::printf("FAIL writer did not restart after shutdown\n");
      return 1;
    }
    w.shutdown(out2);
  }
  std::printf("PASS shutdown drains return, discards queued index and restarts lazily\n");

  std::printf("PASS R08F-FINAL persist writer concurrency/queue tests\n");
  return 0;
}
