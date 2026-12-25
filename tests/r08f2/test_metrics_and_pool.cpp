// R08F2-ANTIGRAVITY host unit + concurrency test for manga_net_metrics.h
// Zero external dependencies (compiles with ASan/UBSan and TSan on host).
#include <cassert>
#include <cstdio>
#include <thread>
#include <vector>
#include "manga_net_metrics.h"

int main() {
  manga_net::Reset();
  auto z = manga_net::Read();
  assert(z.requests == 0 && z.bytes == 0 && z.newConns == 0 && z.reusedConns == 0);

  // Sequential accounting checks
  manga_net::RecordHttp(1024, 1, 0, false, false, 12, 24, 48, 80, 120);
  manga_net::RecordHttp(2048, 0, 2, false, true, 0, 0, 0, 30, 50);
  manga_net::RecordHttp(0, 1, 0, true, false, 5, 10, 0, 0, 200);
  manga_net::RecordParse(9);
  manga_net::RecordQueueWait(15);
  manga_net::RecordDedupWait();
  manga_net::RecordDedupHit();

  auto s = manga_net::Read();
  assert(s.requests == 3);
  assert(s.bytes == 3072);
  assert(s.newConns == 2);
  assert(s.reusedConns == 1);
  assert(s.redirects == 2);
  assert(s.retries == 1);
  assert(s.timeouts == 1);
  assert(s.dnsMsTotal == 17);
  assert(s.tcpMsTotal == 34);
  assert(s.tlsMsTotal == 48);
  assert(s.ttfbMsTotal == 110);
  assert(s.transferMsTotal == 60);
  assert(s.totalMsTotal == 370);
  assert(s.parseMsTotal == 9);
  assert(s.queueWaitMsTotal == 15);
  assert(s.dedupWaits == 1);
  assert(s.dedupHits == 1);

  // Negative/edge durations must never underflow
  manga_net::Reset();
  manga_net::RecordHttp(100, -1, -1, false, false, -5, -5, -5, 50, 20);
  auto e = manga_net::Read();
  assert(e.requests == 1 && e.reusedConns == 1 && e.newConns == 0);
  assert(e.redirects == 0 && e.dnsMsTotal == 0 && e.transferMsTotal == 0);

  // Multi-thread lock-free stress test (4 threads x 10000 ops)
  manga_net::Reset();
  std::vector<std::thread> ts;
  for (int t = 0; t < 4; ++t) {
    ts.emplace_back([]() {
      for (int i = 0; i < 10000; ++i) {
        manga_net::RecordHttp(10, i % 2, 0, false, false, 1, 1, 1, 2, 4);
        manga_net::RecordParse(1);
        manga_net::RecordQueueWait(1);
        manga_net::RecordDedupWait();
        manga_net::RecordDedupHit();
      }
    });
  }
  for (auto &th : ts) th.join();
  auto m = manga_net::Read();
  assert(m.requests == 40000);
  assert(m.bytes == 400000);
  assert(m.newConns == 20000 && m.reusedConns == 20000);
  assert(m.parseMsTotal == 40000);
  assert(m.queueWaitMsTotal == 40000);
  assert(m.dedupWaits == 40000 && m.dedupHits == 40000);

  std::printf("PASS r08f2 metrics unit + concurrency test (40k ops)\n");
  return 0;
}
