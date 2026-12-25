// Manga3DS R08F1-EXP lightweight UI performance instrumentation.
// In-memory ring buffers only: zero SD writes per frame, zero heap allocations
// on the hot path. Controlled by audit19::logging23() (or R08F1_UI_PERF=1 on host).
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>

#ifdef __3DS__
#include <3ds.h>
#include <malloc.h>
#else
#include <ctime>
#endif

namespace uiperf {

enum MetricId {
  kFrameUpdate = 0,
  kFrameRender,
  kInputToPresent,
  kScreenTransition,
  kSettingsOpen,
  kListRebuild,
  kGroupCandidates,
  kCoverLoad,
  kTextureUpload,
  kBlockingOp,
  kHttpParse,
  kMenuSort,
  kMetricCount
};

inline const char *MetricName(MetricId id) {
  static const char *const kNames[kMetricCount] = {
      "frame_update", "frame_render", "input_to_present", "screen_transition",
      "settings_open", "list_rebuild", "group_candidates", "cover_load",
      "texture_upload", "blocking_op", "http_parse", "menu_sort"};
  return (id >= 0 && id < kMetricCount) ? kNames[id] : "unknown";
}

struct Ring {
  static constexpr size_t kCap = 256;
  uint32_t samples[kCap] = {}; // microseconds
  size_t count = 0;
  size_t head = 0;
  uint64_t totalCount = 0;
  uint64_t sumUs = 0;
  uint32_t maxUs = 0;
  uint32_t over16 = 0; // > 16.7 ms
  uint32_t over33 = 0; // > 33.3 ms
  uint32_t over50 = 0; // > 50.0 ms

  void Reset() {
    count = 0;
    head = 0;
    totalCount = 0;
    sumUs = 0;
    maxUs = 0;
    over16 = 0;
    over33 = 0;
    over50 = 0;
  }

  void RecordUs(uint32_t us) {
    samples[head] = us;
    head = (head + 1) % kCap;
    if (count < kCap) ++count;
    ++totalCount;
    sumUs += us;
    if (us > maxUs) maxUs = us;
    if (us > 16700u) ++over16;
    if (us > 33300u) ++over33;
    if (us > 50000u) ++over50;
  }
};

struct Summary {
  uint64_t samples = 0;
  uint32_t medianUs = 0;
  uint32_t p95Us = 0;
  uint32_t p99Us = 0;
  uint32_t maxUs = 0;
  uint32_t over16 = 0;
  uint32_t over33 = 0;
  uint32_t over50 = 0;
};

inline Summary Summarize(const Ring &r) {
  Summary s;
  s.samples = r.totalCount;
  s.maxUs = r.maxUs;
  s.over16 = r.over16;
  s.over33 = r.over33;
  s.over50 = r.over50;
  if (r.count == 0) return s;
  uint32_t tmp[Ring::kCap];
  for (size_t i = 0; i < r.count; ++i) tmp[i] = r.samples[i];
  std::sort(tmp, tmp + r.count);
  auto pct = [&](size_t p) -> uint32_t {
    size_t idx = (r.count - 1) * p / 100;
    return tmp[idx];
  };
  s.medianUs = pct(50);
  s.p95Us = pct(95);
  s.p99Us = pct(99);
  return s;
}

struct State {
  Ring rings[kMetricCount];
  uint64_t peakRamBytes = 0;
  bool enabled = false;
  uint32_t lastFlushCount = 0;
};

inline State &GetState() {
  static State st;
  return st;
}

inline void SetEnabled(bool on) { GetState().enabled = on; }
inline bool Enabled() { return GetState().enabled; }

inline void Reset() {
  State &st = GetState();
  for (auto &r : st.rings) r.Reset();
  st.peakRamBytes = 0;
  st.lastFlushCount = 0;
}

inline uint64_t NowUs() {
#ifdef __3DS__
  return (uint64_t)(svcGetSystemTick() * 1000000ULL / SYSCLOCK_ARM11);
#else
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000ULL;
#endif
}

inline void SampleRam() {
  State &st = GetState();
  if (!st.enabled) return;
#ifdef __3DS__
  struct mallinfo mi = mallinfo();
  uint64_t used = (uint64_t)(mi.uordblks > 0 ? mi.uordblks : 0);
  if (used > st.peakRamBytes) st.peakRamBytes = used;
#endif
}

inline void Record(MetricId id, uint64_t startUs) {
  State &st = GetState();
  if (!st.enabled || id < 0 || id >= kMetricCount) return;
  uint64_t endUs = NowUs();
  uint32_t dt = endUs >= startUs ? (uint32_t)std::min<uint64_t>(endUs - startUs, 0xFFFFFFFFULL) : 0;
  st.rings[id].RecordUs(dt);
}

inline void RecordUs(MetricId id, uint32_t dtUs) {
  State &st = GetState();
  if (!st.enabled || id < 0 || id >= kMetricCount) return;
  st.rings[id].RecordUs(dtUs);
}

template <typename EmitFn>
inline void DumpSummary(EmitFn &&emit) {
  State &st = GetState();
  char buf[256];
  for (int i = 0; i < kMetricCount; ++i) {
    if (st.rings[i].totalCount == 0) continue;
    Summary s = Summarize(st.rings[i]);
    std::snprintf(buf, sizeof(buf),
                  "ui_perf metric=%s n=%llu med_us=%u p95_us=%u p99_us=%u max_us=%u gt16=%u gt33=%u gt50=%u\n",
                  MetricName((MetricId)i), (unsigned long long)s.samples,
                  s.medianUs, s.p95Us, s.p99Us, s.maxUs,
                  s.over16, s.over33, s.over50);
    emit(buf);
  }
  if (st.peakRamBytes > 0) {
    std::snprintf(buf, sizeof(buf), "ui_perf peak_ram_bytes=%llu\n",
                  (unsigned long long)st.peakRamBytes);
    emit(buf);
  }
}

struct Scope {
  MetricId id;
  uint64_t start;
  bool active;
  explicit Scope(MetricId m) : id(m), start(0), active(Enabled()) {
    if (active) start = NowUs();
  }
  ~Scope() {
    if (active) Record(id, start);
  }
};

} // namespace uiperf
