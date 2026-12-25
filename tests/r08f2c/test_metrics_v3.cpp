// R08F2C host unit test: voluntary curl=42 cancels are counted separately
// from real failures. Runs under ASan/UBSan and TSan.
#include <cassert>
#include <cstdio>
#include <thread>
#include <vector>
#include "manga_net_metrics.h"

int main() {
  manga_net::Reset();

  // Successful new + reused.
  manga_net::RecordHttp(100, 1, 0, false, false, 5, 10, 20, 30, 80, true, false);
  manga_net::RecordHttp(200, 0, 0, false, false, 0, 0, 0, 10, 40, true, false);
  // Real error before connection: failure, not reused.
  manga_net::RecordHttp(0, 0, 0, true, true, 7, 0, 0, 0, 300, false, false);
  // Voluntary curl=42 on a reused connection: cancel, not failure, not reused.
  manga_net::RecordHttp(50, 0, 0, false, false, 0, 0, 0, 20, 90, false, true);
  // Voluntary curl=42 after a new connection was opened: new + cancel, no failure.
  manga_net::RecordHttp(60, 1, 0, false, false, 0, 8, 15, 25, 100, false, true);

  auto s = manga_net::ReadDelta();
  assert(s.requests == 5);
  assert(s.bytes == 410);
  assert(s.newConns == 2);
  assert(s.reusedConns == 1);
  assert(s.failures == 1);
  assert(s.cancels == 2);
  assert(s.timeouts == 1);
  assert(s.retries == 1);

  auto empty = manga_net::ReadDelta();
  assert(empty.requests == 0 && empty.cancels == 0 && empty.failures == 0);

  manga_net::Reset();
  auto z = manga_net::ReadDelta();
  assert(z.requests == 0 && z.cancels == 0 && z.failures == 0);

  // Concurrent mixed recording keeps totals exact.
  const int kThreads = 4, kPer = 2500;
  std::vector<std::thread> ts;
  for (int t = 0; t < kThreads; ++t) {
    ts.emplace_back([t]() {
      for (int i = 0; i < kPer; ++i) {
        const int kind = (i + t) % 3;
        if (kind == 0)
          manga_net::RecordHttp(10, 0, 0, false, false, 0, 0, 0, 1, 2, false, true);
        else if (kind == 1)
          manga_net::RecordHttp(10, 0, 0, false, false, 0, 0, 0, 1, 2, false);
        else
          manga_net::RecordHttp(10, 1, 0, false, false, 0, 0, 0, 1, 2, true);
      }
    });
  }
  for (auto &w : ts) w.join();
  auto m = manga_net::ReadDelta();
  assert(m.requests == (uint64_t)(kThreads * kPer));
  assert(m.cancels + m.failures + m.newConns == (uint64_t)(kThreads * kPer));

  printf("PASS r08f2c metrics v3 cancel/failure separation\n");
  return 0;
}
