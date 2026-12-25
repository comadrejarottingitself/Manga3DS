// R11-DOWNLOAD-FINAL host unit, stress, and TSan test suite.
// Tests: fast_cbz_writer, manga_image_probe, download_metrics, download_pipeline,
// multi-threaded ordered commit under tight memory budget, oversized pages,
// cancellation during every phase, error handling, and CRC-32 accuracy.
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "manga_image_probe.h"
#include "shared/download_metrics.h"
#include "shared/download_pipeline.h"
#include "shared/fast_cbz_writer.h"

static uint64_t TestClockMs() {
  using namespace std::chrono;
  return (uint64_t)duration_cast<milliseconds>(
             steady_clock::now().time_since_epoch())
      .count();
}

static std::string MakeValidPng(size_t payloadBytes, uint8_t seed) {
  std::string s;
  s.reserve(payloadBytes + 32);
  // PNG signature
  const char sig[8] = {'\x89', 'P', 'N', 'G', '\r', '\n', '\x1a', '\n'};
  s.append(sig, 8);
  // Fill body with deterministic bytes
  s.resize(8 + payloadBytes, (char)seed);
  for (size_t i = 0; i < payloadBytes; i += 37)
    s[8 + i] = (char)((seed + i) & 0xFF);
  // Valid IEND trailer: len=0, "IEND", CRC
  const char iend[12] = {0, 0, 0, 0, 'I', 'E', 'N', 'D',
                         '\xae', '\x42', '\x60', '\x82'};
  s.append(iend, 12);
  return s;
}

static std::string MakeValidJpeg(size_t payloadBytes, uint8_t seed) {
  std::string s;
  s.reserve(payloadBytes + 16);
  s.push_back((char)0xFF);
  s.push_back((char)0xD8);
  s.push_back((char)0xFF);
  s.push_back((char)0xE0);
  s.resize(4 + payloadBytes, (char)seed);
  for (size_t i = 0; i < payloadBytes; ++i) {
    // Avoid accidental FF D9 in payload.
    uint8_t v = (uint8_t)((seed + i * 13) & 0xFF);
    if (v == 0xFF) v = 0xFE;
    s[4 + i] = (char)v;
  }
  s.push_back((char)0xFF);
  s.push_back((char)0xD9);
  return s;
}

static std::atomic<int> g_pass{0};
#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond);             \
      std::exit(1);                                                            \
    }                                                                          \
    g_pass.fetch_add(1, std::memory_order_relaxed);                            \
  } while (0)

static void TestCrc32Vectors() {
  CHECK(fast_cbz::Crc32(nullptr, 0) == 0u);
  const uint8_t empty[] = {0};
  CHECK(fast_cbz::Crc32(empty, 0) == 0u);
  const char *vec = "123456789";
  CHECK(fast_cbz::Crc32((const uint8_t *)vec, 9) == 0xCBF43926u);
  // Multi-length check against known IEEE CRC-32 values
  const char *abc = "abc";
  CHECK(fast_cbz::Crc32((const uint8_t *)abc, 3) == 0x352441C2u);
  const char *s1 = "a";
  CHECK(fast_cbz::Crc32((const uint8_t *)s1, 1) == 0xE8B7BE43u);
  const char *s4 = "abcd";
  CHECK(fast_cbz::Crc32((const uint8_t *)s4, 4) == 0xED82CD11u);
}

static void TestFastCbzWriter(const std::string &dir) {
  const std::string cbzPath = dir + "/r11_test_chapter.cbz";
  fast_cbz::Writer w(64u * 1024u, TestClockMs);
  CHECK(w.Open(cbzPath));
  CHECK(w.IsOpen());

  std::string p1 = MakeValidJpeg(1024, 11);
  std::string p2 = MakeValidPng(256u * 1024u + 137, 22);
  std::string p3 = MakeValidJpeg(512u * 1024u + 7, 33);
  std::string p4 = MakeValidPng(55, 44);

  CHECK(w.AddStoredFile("0001.jpg", (const uint8_t *)p1.data(), p1.size()));
  CHECK(w.AddStoredFile("0002.png", (const uint8_t *)p2.data(), p2.size()));
  CHECK(w.AddStoredFile("0003.jpg", (const uint8_t *)p3.data(), p3.size()));
  CHECK(w.AddStoredFile("0004.png", (const uint8_t *)p4.data(), p4.size()));
  CHECK(w.Finish(true));
  CHECK(!w.IsOpen());
  CHECK(!w.Failed());

  const auto st = w.GetStats();
  CHECK(st.entries == 4u);
  CHECK(st.seeks == 0u);
  CHECK(st.payloadBytes == (uint64_t)(p1.size() + p2.size() + p3.size() + p4.size()));
  CHECK(st.bytesWritten > st.payloadBytes);

  // Error path checks.
  CHECK(!w.Open(""));
  CHECK(w.Failed());
  CHECK(!w.AddStoredFile("0001.jpg", (const uint8_t *)p1.data(), p1.size()));

  // Buffer reuse & release.
  const std::string cbzPath2 = dir + "/r11_test_reuse.cbz";
  CHECK(w.Open(cbzPath2));
  CHECK(w.AddStoredFile("0001.jpg", (const uint8_t *)p1.data(), p1.size()));
  w.Abort();
  CHECK(!w.IsOpen());
  w.ReleaseBuffer();
  CHECK(w.BufferCapacity() == 0u);
  std::remove(cbzPath2.c_str());

  // Large chapter test (16 MiB across 8 entries).
  const std::string bigPath = dir + "/r11_test_big.cbz";
  fast_cbz::Writer big(256u * 1024u, TestClockMs);
  CHECK(big.Open(bigPath));
  std::string chunk = MakeValidPng(2u * 1024u * 1024u, 77);
  for (int i = 1; i <= 8; ++i) {
    char name[24];
    std::snprintf(name, sizeof(name), "%04d.png", i);
    CHECK(big.AddStoredFile(name, (const uint8_t *)chunk.data(), chunk.size()));
  }
  CHECK(big.Finish(true));
  CHECK(big.GetStats().entries == 8u);
  CHECK(big.GetStats().seeks == 0u);
  CHECK(big.GetStats().payloadBytes == (uint64_t)chunk.size() * 8ull);
  std::remove(bigPath.c_str());
}

static void TestImageProbe() {
  std::string goodJpg = MakeValidJpeg(200000, 5);
  CHECK(m3::imageCompleteBytes((const uint8_t *)goodJpg.data(), goodJpg.size()));

  std::string goodPng = MakeValidPng(200000, 9);
  CHECK(m3::imageCompleteBytes((const uint8_t *)goodPng.data(), goodPng.size()));

  // Truncated PNG (missing IEND).
  std::string badPng = goodPng.substr(0, goodPng.size() - 20);
  CHECK(!m3::imageCompleteBytes((const uint8_t *)badPng.data(), badPng.size()));

  // PNG with small trailing padding still passes.
  std::string padPng = goodPng + std::string(16, '\0');
  CHECK(m3::imageCompleteBytes((const uint8_t *)padPng.data(), padPng.size()));

  // Truncated JPEG whose only FF D9 is inside an EXIF thumbnail header.
  std::string exifTrunc = MakeValidJpeg(400000, 12);
  exifTrunc[100] = (char)0xFF;
  exifTrunc[101] = (char)0xD9;
  exifTrunc.resize(exifTrunc.size() - 2); // strip real EOI
  CHECK(!m3::imageCompleteBytes((const uint8_t *)exifTrunc.data(), exifTrunc.size()));

  // HTML error body rejected.
  std::string html = "<html><body>403 Forbidden</body></html>";
  CHECK(!m3::imageCompleteBytes((const uint8_t *)html.data(), html.size()));
  CHECK(!m3::imageCompleteBytes((const uint8_t *)"", 0));
}

static void TestMetricsAndNulSanitizer() {
  char buf[64] = "menu_http provider=\0rest=ok\n";
  download_metrics::SanitizeEmbeddedNuls(buf, 28);
  CHECK(std::strcmp(buf, "menu_http provider=?rest=ok\n") == 0);
  CHECK(download_metrics::SafeProvider('\0') == '?');
  CHECK(download_metrics::SafeProvider('P') == 'P');
  CHECK(download_metrics::SafeProvider('K') == 'K');
  CHECK(download_metrics::EffectiveKiBs(102400, 1000) > 99.9);
  CHECK(download_metrics::EffectiveKiBs(102400, 1000) < 100.1);
  CHECK(download_metrics::EffectiveKiBs(0, 1000) == 0.0);
  CHECK(download_metrics::EffectiveKiBs(1000, 0) == 0.0);

  download_metrics::PageSample ps;
  ps.provider = '\0';
  ps.chapterIndex = 1;
  ps.chapterTotal = 3;
  ps.pageIndex = 5;
  ps.pageTotal = 20;
  ps.result = "ok";
  ps.bytes = 800000;
  ps.reusedConn = true;
  ps.netWallMs = 2000;
  std::string pl = download_metrics::FormatPage(ps);
  CHECK(pl.find("provider=?") != std::string::npos);
  CHECK(pl.find("conn=reuse") != std::string::npos);
  CHECK(pl.find("kibs=") != std::string::npos);
  CHECK(pl.find("crc_ms=") != std::string::npos);
  CHECK(pl.find("write_ms=") != std::string::npos);
  CHECK(pl.find("sync_ms=") != std::string::npos);
  CHECK(pl.find("ram_peak_kb=") != std::string::npos);
  CHECK(!pl.empty() && pl.back() == '\n');
  CHECK(pl.find('\0') == std::string::npos);

  download_metrics::ChapterSummary cs;
  cs.provider = 'P';
  cs.pages = 26;
  cs.bytes = 20000000;
  cs.mode = "pipe2";
  cs.seeks = 0;
  cs.totalMs = 100000;
  std::string cl = download_metrics::FormatChapter(cs);
  CHECK(cl.find("download_chapter provider=P") != std::string::npos);
  CHECK(cl.find("seeks=0") != std::string::npos);
  CHECK(cl.find("mode=pipe2") != std::string::npos);
  CHECK(cl.find("lib_ms=") != std::string::npos);
  CHECK(cl.find("cover_ms=") != std::string::npos);
  CHECK(!cl.empty() && cl.back() == '\n');
}

static void TestPipelinePolicies() {
  auto oldCfg = download_pipeline::PipelineConfig::ForDevice(false, 'P');
  auto newCfg = download_pipeline::PipelineConfig::ForDevice(true, 'P');
  CHECK(oldCfg.maxInFlight == 1);
  CHECK(!oldCfg.useWriterThread);
  CHECK(oldCfg.maxBufferedBytes == 4u * 1024u * 1024u);
  CHECK(newCfg.maxInFlight == 2);
  CHECK(newCfg.useWriterThread);
  CHECK(newCfg.maxBufferedBytes == 12u * 1024u * 1024u);
  CHECK(download_pipeline::PipelineConfig::ClampInFlight(3, false) == 1);
  CHECK(download_pipeline::PipelineConfig::ClampInFlight(3, true) == 2);
  CHECK(download_pipeline::PipelineConfig::ClampInFlight(0, true) == 1);

  CHECK(download_pipeline::IsTransientHttpStatus(429));
  CHECK(download_pipeline::IsTransientHttpStatus(503));
  CHECK(!download_pipeline::IsTransientHttpStatus(404));
  CHECK(!download_pipeline::IsTransientHttpStatus(403));
  CHECK(download_pipeline::IsTransientCurlError(28));
  CHECK(download_pipeline::IsTransientCurlError(56));
  CHECK(!download_pipeline::IsTransientCurlError(42));
  CHECK(download_pipeline::ShouldRetryPage(1, 28, 0, false));
  CHECK(!download_pipeline::ShouldRetryPage(3, 28, 0, false));
  CHECK(!download_pipeline::ShouldRetryPage(1, 28, 0, true));
  CHECK(download_pipeline::PageRetryBackoffMs(1, 429) >
        download_pipeline::PageRetryBackoffMs(1, 503));

  CHECK(download_pipeline::DynamicChapterEstimateBytes(0) == 8ull * 1024ull * 1024ull);
  CHECK(download_pipeline::DynamicChapterEstimateBytes(1000) == 2ull * 1024ull * 1024ull);
  CHECK(download_pipeline::DynamicChapterEstimateBytes(100ull * 1024ull * 1024ull) ==
        32ull * 1024ull * 1024ull);
  CHECK(download_pipeline::HasSpaceForSingleChapter(20ull * 1024ull * 1024ull,
                                                    8ull * 1024ull * 1024ull,
                                                    8ull * 1024ull * 1024ull));
  CHECK(!download_pipeline::HasSpaceForSingleChapter(12ull * 1024ull * 1024ull,
                                                     8ull * 1024ull * 1024ull,
                                                     8ull * 1024ull * 1024ull));
}

static void TestOrderedQueueConcurrency(const std::string &dir) {
  const int kPages = 40;
  const size_t kBudget = 512u * 1024u;
  download_pipeline::OrderedPageQueue q(2, kBudget);

  const std::string outCbz = dir + "/r11_pipeline_ordered.cbz";
  fast_cbz::Writer writer(64u * 1024u, TestClockMs);
  CHECK(writer.Open(outCbz));

  std::atomic<int> writeCount{0};
  std::atomic<bool> orderOk{true};
  std::thread consumer([&]() {
    download_pipeline::ReadyPage p;
    int expected = 0;
    while (q.PopWait(p)) {
      if (p.index != expected) {
        orderOk.store(false);
        q.Cancel("order mismatch");
        return;
      }
      if (!writer.AddStoredFile(p.entryName.c_str(),
                                (const uint8_t *)p.data.data(), p.data.size())) {
        orderOk.store(false);
        q.Cancel("write failed");
        return;
      }
      ++expected;
      writeCount.fetch_add(1, std::memory_order_relaxed);
    }
  });

  // Two producers pushing even and odd pages out-of-order with jitter.
  auto produce = [&](int start, int step) {
    for (int i = start; i < kPages; i += step) {
      if ((i % 4) == 0)
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
      download_pipeline::ReadyPage p;
      p.index = i;
      p.data = MakeValidPng(64u * 1024u + (size_t)(i * 113), (uint8_t)(i + 1));
      char name[24];
      std::snprintf(name, sizeof(name), "%04d.png", i + 1);
      p.entryName = name;
      CHECK(q.PushWait(std::move(p)));
    }
  };
  std::thread prod0(produce, 1, 2); // intentionally push odd first
  std::thread prod1(produce, 0, 2);
  prod0.join();
  prod1.join();
  q.Close();
  consumer.join();

  CHECK(orderOk.load());
  CHECK(writeCount.load() == kPages);
  CHECK(writer.Finish(true));
  CHECK(writer.GetStats().entries == (uint32_t)kPages);
  CHECK(writer.GetStats().seeks == 0u);
  CHECK(q.PeakCount() <= 3u); // <= maxReadyPages (2) + 1 head-of-line page
  CHECK(q.PeakBytes() <= kBudget + 128u * 1024u);

  // Oversized single page pass-through test (must NOT deadlock).
  download_pipeline::OrderedPageQueue oq(2, 128u * 1024u);
  std::atomic<int> gotBig{0};
  std::thread c2([&]() {
    download_pipeline::ReadyPage p;
    while (oq.PopWait(p)) {
      if (p.index == 0) CHECK(p.data.size() == 512u * 1024u);
      gotBig.fetch_add(1);
    }
  });
  download_pipeline::ReadyPage big;
  big.index = 0;
  big.data.assign(512u * 1024u, 'Z');
  big.entryName = "0001.png";
  CHECK(oq.PushWait(std::move(big)));
  oq.Close();
  c2.join();
  CHECK(gotBig.load() == 1);

  // Cancellation while consumer and producer are active (no deadlock/leak).
  download_pipeline::OrderedPageQueue cq(1, 128u * 1024u);
  std::atomic<bool> consumerExited{false};
  std::thread cc([&]() {
    download_pipeline::ReadyPage p;
    while (cq.PopWait(p)) {
    }
    consumerExited.store(true);
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(10));
  cq.Cancel("user cancelled");
  download_pipeline::ReadyPage late;
  late.index = 0;
  late.data = "late";
  CHECK(!cq.PushWait(std::move(late)));
  cc.join();
  CHECK(consumerExited.load());
  CHECK(cq.IsCancelled());
  CHECK(cq.Error() == "user cancelled");
}

int main(int argc, char **argv) {
  std::string dir = (argc > 1) ? argv[1] : "/tmp";
  TestCrc32Vectors();
  TestFastCbzWriter(dir);
  TestImageProbe();
  TestMetricsAndNulSanitizer();
  TestPipelinePolicies();
  TestOrderedQueueConcurrency(dir);
  std::printf("PASS: %d checks OK (R11 download engine)\n", g_pass.load());
  return 0;
}
