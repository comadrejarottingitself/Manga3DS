// R08F2B host unit + concurrency test for manga_net_metrics.h (delta + failures).
// Compiles with ASan/UBSan and TSan on the host; zero external dependencies.
#include <atomic>
#include <cassert>
#include <cstdio>
#include <thread>
#include <vector>
#include "manga_net_metrics.h"

int main() {
  manga_net::Reset();
  auto z = manga_net::ReadDelta();
  assert(z.requests == 0 && z.bytes == 0 && z.newConns == 0 &&
         z.reusedConns == 0 && z.failures == 0);

  // Successful new connection.
  manga_net::RecordHttp(1000, 1, 0, false, false, 10, 20, 30, 40, 100, true);
  // Successful reused connection.
  manga_net::RecordHttp(2000, 0, 0, false, false, 0, 0, 0, 20, 60, true);
  // Failed before any connection (DNS/TLS/connect error, redirects==0, new==0):
  // must NOT be counted as a reused connection.
  manga_net::RecordHttp(0, 0, 0, true, true, 12, 0, 0, 0, 500, false);

  auto a = manga_net::ReadDelta();
  assert(a.requests == 3);
  assert(a.bytes == 3000);
  assert(a.newConns == 1);
  assert(a.reusedConns == 1);
  assert(a.failures == 1);
  assert(a.timeouts == 1);
  assert(a.retries == 1);
  assert(a.dnsMsTotal == 22);
  assert(a.tcpMsTotal == 20);
  assert(a.tlsMsTotal == 30);
  assert(a.ttfbMsTotal == 60);        // 40 + 20, failed one has ttfb 0
  assert(a.transferMsTotal == 100);   // (100-40) + (60-20)
  assert(a.totalMsTotal == 660);

  // Second delta must be empty (counters are monotonic, baseline advanced).
  auto b = manga_net::ReadDelta();
  assert(b.requests == 0 && b.bytes == 0 && b.newConns == 0 &&
         b.reusedConns == 0 && b.failures == 0);

  // Cumulative Read still holds the totals.
  auto c = manga_net::Read();
  assert(c.requests == 3 && c.bytes == 3000);

  // Reset clears counters AND delta baseline.
  manga_net::Reset();
  auto d = manga_net::ReadDelta();
  assert(d.requests == 0 && d.bytes == 0);
  manga_net::RecordHttp(5, 0, 0, false, false, 0, 0, 0, 0, 0, true);
  auto e = manga_net::ReadDelta();
  assert(e.requests == 1 && e.reusedConns == 1);

  // Concurrent recording + concurrent delta readers: every recorded request is
  // accounted exactly once across the summed deltas.
  manga_net::Reset();
  const int kThreads = 4;
  const int kPerThread = 5000;
  std::atomic<int> stopDeltas{0};
  std::atomic<uint64_t> deltaSum{0};
  std::thread reader([&]() {
    while (!stopDeltas.load(std::memory_order_acquire)) {
      auto s = manga_net::ReadDelta();
      deltaSum.fetch_add(s.requests, std::memory_order_relaxed);
    }
  });
  std::vector<std::thread> writers;
  for (int t = 0; t < kThreads; ++t) {
    writers.emplace_back([t]() {
      for (int i = 0; i < kPerThread; ++i) {
        const bool ok = (i % 7) != 0;
        manga_net::RecordHttp(ok ? 16 : 0, ok ? 1 : 0, 0, !ok, false,
                              0, 0, 0, 0, 1, ok);
      }
    });
  }
  for (auto &w : writers) w.join();
  stopDeltas.store(1, std::memory_order_release);
  reader.join();
  auto tail = manga_net::ReadDelta();
  deltaSum.fetch_add(tail.requests, std::memory_order_relaxed);
  assert(deltaSum.load() == (uint64_t)(kThreads * kPerThread));
  auto fin = manga_net::Read();
  assert(fin.requests == (uint64_t)(kThreads * kPerThread));
  const int perThreadOk = kPerThread - (kPerThread + 6) / 7; // i%7==0 fails
  assert(fin.newConns == (uint64_t)(kThreads * perThreadOk));

  printf("PASS r08f2b metrics v2 unit + delta concurrency test\n");
  return 0;
}
