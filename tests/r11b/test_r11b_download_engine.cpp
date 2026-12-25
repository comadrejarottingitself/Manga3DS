// R11B-DOWNLOAD-FINAL host unit, regression, stress and TSan test suite.
// Covers: FastCbzWriter (coalesced/stressed/error paths), integrity helper,
// extended metrics, OrderedPageQueue gap detection, ChapterStaging (R11
// dropped-pages regression), ChapterCommitSession threaded and inline modes,
// out-of-order delivery, large pages, cancellation during drain, missing
// pages, write failures (ENOSPC /dev/full) and concurrency.
#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "manga_image_probe.h"
#include "shared/download_metrics.h"
#include "shared/download_pipeline.h"
#include "shared/fast_cbz_writer.h"

using download_pipeline::ChapterCommitSession;
using download_pipeline::OrderedPageQueue;
using download_pipeline::ReadyPage;

static uint64_t TestClockMs() {
  using namespace std::chrono;
  return (uint64_t)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

static std::string MakeValidPng(size_t payloadBytes, uint8_t seed) {
  std::string s;
  s.reserve(payloadBytes + 32);
  const char sig[8] = {'\x89', 'P', 'N', 'G', '\r', '\n', '\x1a', '\n'};
  s.append(sig, 8);
  s.resize(8 + payloadBytes, (char)seed);
  for (size_t i = 0; i < payloadBytes; i += 37)
    s[8 + i] = (char)((seed + i) & 0xFF);
  const char iend[12] = {0, 0, 0, 0, 'I', 'E', 'N', 'D', '\xae', '\x42', '\x60', '\x82'};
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
    uint8_t v = (uint8_t)((seed + i * 13) & 0xFF);
    if (v == 0xFF) v = 0xFE;
    s[4 + i] = (char)v;
  }
  s.push_back((char)0xFF);
  s.push_back((char)0xD9);
  return s;
}

static std::atomic<int> g_pass{0};
#define CHECK(cond)                                                          \
  do {                                                                       \
    if (!(cond)) {                                                           \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond);           \
      std::exit(1);                                                          \
    }                                                                        \
    g_pass.fetch_add(1, std::memory_order_relaxed);                          \
  } while (0)

struct ManifestEntry {
  std::string name;
  size_t size;
};
static void WriteManifest(const std::string &cbzPath, const std::vector<ManifestEntry> &entries) {
  std::vector<ManifestEntry> sorted = entries;
  std::sort(sorted.begin(), sorted.end(), [](const ManifestEntry &a, const ManifestEntry &b) {
    return a.name < b.name;
  });
  std::ofstream f((cbzPath + ".manifest").c_str(), std::ios::binary | std::ios::trunc);
  CHECK(f.good());
  for (size_t i = 0; i < sorted.size(); ++i)
    f << sorted[i].name << " " << sorted[i].size << "\n";
  f.close();
  CHECK(f.good());
}

static std::string EntryName(int idx, bool png = true) {
  char name[24];
  std::snprintf(name, sizeof(name), "%04d.%s", idx + 1, png ? "png" : "jpg");
  return std::string(name);
}

static void TestCrc32Vectors() {
  CHECK(fast_cbz::Crc32(nullptr, 0) == 0u);
  const uint8_t empty[] = {0};
  CHECK(fast_cbz::Crc32(empty, 0) == 0u);
  const char *vec = "123456789";
  CHECK(fast_cbz::Crc32((const uint8_t *)vec, 9) == 0xCBF43926u);
  const char *abc = "abc";
  CHECK(fast_cbz::Crc32((const uint8_t *)abc, 3) == 0x352441C2u);
  const char *s4 = "abcd";
  CHECK(fast_cbz::Crc32((const uint8_t *)s4, 4) == 0xED82CD11u);
}

static void TestWriterCoalesce(const std::string &dir) {
  const std::string path = dir + "/r11b_coalesce.cbz";
  fast_cbz::Writer w(2u * 1024u * 1024u, TestClockMs); // 2 MiB buffer
  CHECK(w.Open(path));
  std::vector<ManifestEntry> man;
  std::string p1 = MakeValidJpeg(200000, 1);
  std::string p2 = MakeValidPng(220000, 2);
  std::string p3 = MakeValidJpeg(180000, 3);
  std::string p4 = MakeValidPng(160000, 4);
  std::string names[4] = {"0001.jpg", "0002.png", "0003.jpg", "0004.png"};
  std::string *pages[4] = {&p1, &p2, &p3, &p4};
  for (int i = 0; i < 4; ++i) {
    CHECK(w.AddStoredFile(names[i].c_str(), (const uint8_t *)pages[i]->data(), pages[i]->size()));
    ManifestEntry m;
    m.name = names[i];
    m.size = pages[i]->size();
    man.push_back(m);
  }
  // Nothing flushed yet: all four entries coalesced in RAM.
  CHECK(w.GetStats().writeCalls == 0u);
  CHECK(w.Finish(true));
  const auto &st = w.GetStats();
  CHECK(st.entries == 4u);
  CHECK(st.seeks == 0u);
  CHECK(st.writeCalls == 1u); // header+payloads+CD+EOCD in ONE fwrite
  CHECK(st.writeBytes == st.bytesWritten);
  CHECK(st.payloadBytes == p1.size() + p2.size() + p3.size() + p4.size());
  CHECK(st.shortWrites == 0u);
  CHECK(w.LastError().empty());
  CHECK(w.ExpectedArchiveBytes() == st.bytesWritten);
  WriteManifest(path, man);
}

static void TestWriterStreamingAndErrors(const std::string &dir) {
  // Large entry with a small buffer must stream in chunks <= buffer size.
  const std::string path = dir + "/r11b_large.cbz";
  fast_cbz::Writer w(64u * 1024u, TestClockMs);
  CHECK(w.Open(path));
  std::vector<ManifestEntry> man;
  std::string big = MakeValidPng(1500000, 9);
  std::string small = MakeValidJpeg(30000, 10);
  CHECK(w.AddStoredFile("0001.png", (const uint8_t *)big.data(), big.size()));
  CHECK(w.AddStoredFile("0002.jpg", (const uint8_t *)small.data(), small.size()));
  ManifestEntry m1 = {"0001.png", big.size()};
  ManifestEntry m2 = {"0002.jpg", small.size()};
  man.push_back(m1);
  man.push_back(m2);
  CHECK(w.Finish(true));
  const auto &st = w.GetStats();
  CHECK(st.entries == 2u);
  CHECK(st.seeks == 0u);
  CHECK(st.writeCalls > 1u);
  CHECK(st.maxWriteCallBytes <= 64u * 1024u);
  CHECK(st.writeBytes == st.bytesWritten);
  CHECK(st.payloadBytes == big.size() + small.size());
  WriteManifest(path, man);

  // Error paths capture stage and errno explicitly.
  const std::string reuse = dir + "/r11b_errors.cbz";
  CHECK(!w.Open(""));
  CHECK(w.Failed());
  CHECK(w.LastErrorStage() == "open");
  CHECK(w.LastErrno() == EINVAL);
  CHECK(!w.Open(dir + "/no_such_dir_zzz/none.cbz"));
  CHECK(w.Failed());
  CHECK(w.LastErrorStage() == "open");
  CHECK(w.LastErrno() != 0);

  // /dev/full: fwrite fails with ENOSPC on flush/write (Linux host).
  fast_cbz::Writer full(16u * 1024u, TestClockMs);
  if (full.Open("/dev/full")) {
    std::string page = MakeValidPng(128u * 1024u, 5);
    const bool added = full.AddStoredFile("0001.png", (const uint8_t *)page.data(), page.size());
    CHECK(!added || !full.Finish(true));
    CHECK(full.Failed());
    CHECK(std::string(full.LastErrorStage()) == "write" ||
          std::string(full.LastErrorStage()) == "flush");
    CHECK(full.LastErrno() == ENOSPC || full.LastErrno() == EIO);
    CHECK(!full.AddStoredFile("0002.png", (const uint8_t *)page.data(), page.size()));
  }
  (void)reuse;
}

static void TestIntegrityHelper() {
  auto ok = download_pipeline::CheckArchiveIntegrity(1000, 1000, 3, 900, 3, 900, 3, 900);
  CHECK(ok.ok);
  CHECK(download_pipeline::CheckArchiveIntegrity(10, 1000, 3, 900, 3, 900, 3, 900).reason ==
        std::string("file_too_small"));
  CHECK(download_pipeline::CheckArchiveIntegrity(999, 1000, 3, 900, 3, 900, 3, 900).reason ==
        std::string("size_mismatch"));
  CHECK(download_pipeline::CheckArchiveIntegrity(1000, 1000, 2, 900, 3, 900, 3, 900).reason ==
        std::string("writer_entry_count"));
  CHECK(download_pipeline::CheckArchiveIntegrity(1000, 1000, 3, 899, 3, 900, 3, 900).reason ==
        std::string("writer_payload_bytes"));
  CHECK(download_pipeline::CheckArchiveIntegrity(1000, 1000, 3, 900, 3, 900, 2, 900).reason ==
        std::string("zip_entry_count"));
  CHECK(download_pipeline::CheckArchiveIntegrity(1000, 1000, 3, 900, 3, 900, 3, 880).reason ==
        std::string("zip_payload_bytes"));
  // -1 skips re-open check (used when only writer stats are available).
  CHECK(download_pipeline::CheckArchiveIntegrity(1000, 1000, 3, 900, 3, 900, -1, 0).ok);
}

static void TestMetricsExtended() {
  download_metrics::PageSample ps;
  ps.provider = 'P';
  ps.chapterIndex = 1; ps.chapterTotal = 3;
  ps.pageIndex = 2; ps.pageTotal = 19;
  ps.bytes = 1024000; ps.netWallMs = 5000; ps.validateMs = 1;
  ps.crcMs = 12; ps.writeMs = 8000; ps.procMs = 3;
  ps.writeCalls = 2; ps.writeBytes = 1024000; ps.writerWaitMs = 1500;
  ps.ramKiB = 12000; ps.ramPeakKiB = 22000;
  const std::string pl = download_metrics::FormatPage(ps);
  CHECK(pl.find("write_ms=8000") != std::string::npos);
  CHECK(pl.find("w_calls=2") != std::string::npos);
  CHECK(pl.find("w_bytes=1024000") != std::string::npos);
  CHECK(pl.find("w_wait_ms=1500") != std::string::npos);
  CHECK(pl.find("proc_ms=3") != std::string::npos);
  CHECK(pl.back() == '\n' && pl.size() < 900);

  download_metrics::ChapterSummary cs;
  cs.provider = 'P'; cs.chapterIndex = 1; cs.chapterTotal = 3;
  cs.pages = 19; cs.writtenPages = 19; cs.bytes = 29112603; cs.zipBytes = 29113500;
  cs.zipEntries = 19; cs.mode = "pipe2"; cs.inFlight = 2;
  cs.writeCalls = 20; cs.writeBytes = 29113500; cs.maxWriteCallMs = 16000;
  cs.maxWriteCallBytes = 2500000; cs.writeMs = 333943; cs.flushMs = 1;
  cs.syncMs = 5; cs.closeMs = 2; cs.verifyMs = 40; cs.renameMs = 10;
  cs.writerWaitMs = 120; cs.drainWaitMs = 30; cs.totalMs = 345402;
  cs.failStage = "verify"; cs.failErrno = 0; cs.failPage = 4;
  cs.ramPeakKiB = 22860;
  const std::string cl = download_metrics::FormatChapter(cs);
  CHECK(cl.find("written=19") != std::string::npos);
  CHECK(cl.find("zip_bytes=29113500") != std::string::npos);
  CHECK(cl.find("w_calls=20") != std::string::npos);
  CHECK(cl.find("w_max_ms=16000") != std::string::npos);
  CHECK(cl.find("w_wait_ms=120") != std::string::npos);
  CHECK(cl.find("drain_wait_ms=30") != std::string::npos);
  CHECK(cl.find("flush_ms=1") != std::string::npos);
  CHECK(cl.find("verify_ms=40") != std::string::npos);
  CHECK(cl.find("fail_stage=verify") != std::string::npos);
  CHECK(cl.find("fail_page=4") != std::string::npos);
  CHECK(cl.back() == '\n' && cl.size() < 1100 && cl.find('\0') == std::string::npos);

  const std::string el = download_metrics::FormatError('P', 1, 3, "write", "fwrite_short_write", 28, 4, 19, 100000, 0, 0);
  CHECK(el.find("download_error provider=P ch=1/3 stage=write errno=28") != std::string::npos);
  CHECK(el.find("written=4/19") != std::string::npos);
  CHECK(el.back() == '\n' && el.size() < 640);
}

static void TestQueueGapAndExpected() {
  // Closing with a gap must be reported, never silently accepted.
  OrderedPageQueue q(4, 4u * 1024u * 1024u);
  q.SetExpected(4);
  ReadyPage p0; p0.index = 0; p0.data = "aaa"; p0.entryName = "0001.png";
  ReadyPage p2; p2.index = 2; p2.data = "bbb"; p2.entryName = "0003.png";
  CHECK(q.TryPush(std::move(p0)));
  CHECK(q.TryPush(std::move(p2)));
  q.Close();
  ReadyPage out;
  CHECK(q.PopWait(out));
  CHECK(out.index == 0);
  CHECK(!q.PopWait(out));
  CHECK(q.Incomplete());
  CHECK(q.MissingIndex() == 1);

  // Closing after all expected pages: no gap, no incomplete flag.
  OrderedPageQueue okq(4, 4u * 1024u * 1024u);
  okq.SetExpected(3);
  for (int i = 2; i >= 0; --i) {
    ReadyPage p; p.index = i; p.data = "x"; p.entryName = EntryName(i);
    CHECK(okq.TryPush(std::move(p)));
  }
  okq.Close();
  int got = 0;
  while (okq.PopWait(out)) {
    CHECK(out.index == got);
    ++got;
  }
  CHECK(got == 3);
  CHECK(!okq.Incomplete());
  CHECK(okq.MissingIndex() == -1);
}

static void TestStagingNeverDrops() {
  OrderedPageQueue q(1, 256u * 1024u);
  q.SetExpected(5);
  download_pipeline::ChapterStaging st;
  st.Reset(5, &q);
  for (int i = 4; i >= 0; --i) {
    ReadyPage p;
    p.index = i;
    p.data = MakeValidPng(1000 + (size_t)i, (uint8_t)(i + 1));
    p.entryName = EntryName(i);
    CHECK(st.Offer(std::move(p)));
  }
  CHECK(st.AllAccepted());
  CHECK(st.Accepted() == 5);
  CHECK(st.HeldCount() > 0);
  // Drain into queue and pop in order, one page at a time (bounded).
  int popped = 0;
  ReadyPage out;
  for (int guard = 0; guard < 100 && popped < 5; ++guard) {
    st.StageHeld();
    while (q.TryPop(out)) {
      CHECK(out.index == popped);
      ++popped;
    }
  }
  CHECK(popped == 5);
  CHECK(st.HeldEmpty());
  CHECK(st.Rejected() == 0);
}

// R11 regression: out-of-order pages held by the producer must all be written
// in order; the last page(s) must never be discarded (R11 failure mode).
static void TestR11DroppedPagesRegression(const std::string &dir) {
  const int kPages = 19;
  const std::string path = dir + "/r11b_regression.cbz";
  ChapterCommitSession session;
  ChapterCommitSession::Config cfg;
  cfg.expectedPages = kPages;
  cfg.writeBufferBytes = 512u * 1024u;
  cfg.maxReadyPages = 2;
  cfg.maxBufferedBytes = 1024u * 1024u;
  cfg.useWriterThread = true;
  cfg.clockMs = TestClockMs;
  std::atomic<int> nextExpected{0};
  std::atomic<int> events{0};
  std::atomic<bool> orderOk{true};
  std::atomic<uint64_t> seenBytes{0};
  struct Cb {
    static void OnPage(void *user, const download_pipeline::PageEvent &ev) {
      std::atomic<int> *next = static_cast<std::atomic<int> *>(user);
      const int want = next->fetch_add(1, std::memory_order_acq_rel);
      (void)want;
      (void)ev;
    }
  };
  (void)Cb::OnPage;
  cfg.onPage = [](void *user, const download_pipeline::PageEvent &ev) {
    struct Ctx { std::atomic<int> *next; std::atomic<int> *events; std::atomic<bool> *orderOk; std::atomic<uint64_t> *bytes; };
    Ctx *c = static_cast<Ctx *>(user);
    const int want = c->next->fetch_add(1, std::memory_order_acq_rel);
    if (ev.index != want) c->orderOk->store(false, std::memory_order_relaxed);
    c->events->fetch_add(1, std::memory_order_relaxed);
    c->bytes->fetch_add((uint64_t)ev.bytes, std::memory_order_relaxed);
  };
  struct CtxBox { std::atomic<int> *next; std::atomic<int> *events; std::atomic<bool> *orderOk; std::atomic<uint64_t> *bytes; } box{&nextExpected, &events, &orderOk, &seenBytes};
  cfg.pageUser = &box;
  cfg.heapUsedKiB = nullptr;
  CHECK(session.Begin(path, cfg));

  std::vector<ManifestEntry> man;
  std::vector<int> order;
  for (int i = 1; i < kPages; ++i) order.push_back(i);
  order.push_back(0);
  for (size_t oi = 0; oi < order.size(); ++oi) {
    const int i = order[oi];
    ReadyPage p;
    p.index = i;
    p.data = MakeValidPng(64u * 1024u + (size_t)i * 37u, (uint8_t)(i + 1));
    p.entryName = EntryName(i);
    p.netWallMs = 10;
    CHECK(session.OfferPage(std::move(p)));
    if ((oi % 4) == 0) session.Poll();
    ManifestEntry m = {EntryName(i), 64u * 1024u + (size_t)i * 37u + 20u};
    // Exact size: valid png size = payload + 8(sig) + 12(IEND).
    man.push_back(m);
  }
  CHECK(session.HeldCount() > 0);
  auto res = session.Finalize(nullptr);
  CHECK(res.ok);
  CHECK(!res.cancelled);
  CHECK(res.writtenPages == kPages);
  CHECK(res.stats.entries == (uint32_t)kPages);
  CHECK(res.stats.seeks == 0u);
  CHECK(res.stats.writeBytes == res.stats.bytesWritten);
  CHECK(events.load() == kPages);
  CHECK(orderOk.load());
  CHECK(!session.Queue().Incomplete());
  // Written file must exist and have the exact produced size.
  std::ifstream f(path.c_str(), std::ios::binary | std::ios::ate);
  CHECK(f.good());
  const std::streamoff sz = f.tellg();
  CHECK((uint64_t)sz == res.stats.bytesWritten);
  WriteManifest(path, man);
}

static void TestInlineOld3dsMode(const std::string &dir) {
  const int kPages = 12;
  const std::string path = dir + "/r11b_inline.cbz";
  ChapterCommitSession session;
  ChapterCommitSession::Config cfg;
  cfg.expectedPages = kPages;
  cfg.writeBufferBytes = 256u * 1024u;
  cfg.maxReadyPages = 1;
  cfg.maxBufferedBytes = 256u * 1024u;
  cfg.useWriterThread = false;
  cfg.clockMs = TestClockMs;
  CHECK(session.Begin(path, cfg));
  std::vector<ManifestEntry> man;
  std::vector<int> order;
  for (int i = kPages - 1; i >= 0; --i) order.push_back(i);
  for (size_t oi = 0; oi < order.size(); ++oi) {
    const int i = order[oi];
    ReadyPage p;
    p.index = i;
    p.data = MakeValidJpeg(48u * 1024u + (size_t)i * 11u, (uint8_t)(i + 7));
    p.entryName = EntryName(i, false);
    CHECK(session.OfferPage(std::move(p)));
    session.Poll();
    ManifestEntry m = {EntryName(i, false), 48u * 1024u + (size_t)i * 11u + 6u};
    man.push_back(m);
  }
  CHECK(session.HeldCount() > 0);
  auto res = session.Finalize(nullptr);
  CHECK(res.ok);
  CHECK(res.writtenPages == kPages);
  CHECK(res.stats.entries == (uint32_t)kPages);
  CHECK(res.stats.writeBytes == res.stats.bytesWritten);
  CHECK(!session.Queue().Incomplete());
  WriteManifest(path, man);
}

static void TestMissingPageFailsChapter(const std::string &dir) {
  const std::string path = dir + "/r11b_missing.cbz";
  ChapterCommitSession session;
  ChapterCommitSession::Config cfg;
  cfg.expectedPages = 4;
  cfg.writeBufferBytes = 256u * 1024u;
  cfg.maxReadyPages = 2;
  cfg.maxBufferedBytes = 2u * 1024u * 1024u;
  cfg.useWriterThread = true;
  cfg.clockMs = TestClockMs;
  CHECK(session.Begin(path, cfg));
  for (int i = 0; i < 4; ++i) {
    if (i == 1) continue; // page 1 never arrives
    ReadyPage p;
    p.index = i;
    p.data = MakeValidPng(60000, (uint8_t)(i + 1));
    p.entryName = EntryName(i);
    CHECK(session.OfferPage(std::move(p)));
  }
  auto res = session.Finalize(nullptr);
  CHECK(!res.ok);
  CHECK(!res.cancelled);
  CHECK(std::string(res.failStage) == "count" || std::string(res.failStage) == "drain");
  CHECK(res.failPage == 1);
  std::remove(path.c_str());
}

static void TestCancelDuringDrain(const std::string &dir) {
  const std::string path = dir + "/r11b_cancel.cbz";
  ChapterCommitSession session;
  ChapterCommitSession::Config cfg;
  cfg.expectedPages = 20;
  cfg.writeBufferBytes = 64u * 1024u;
  cfg.maxReadyPages = 1;
  cfg.maxBufferedBytes = 128u * 1024u;
  cfg.useWriterThread = true;
  cfg.clockMs = TestClockMs;
  CHECK(session.Begin(path, cfg));
  for (int i = 19; i >= 0; --i) {
    ReadyPage p;
    p.index = i;
    p.data = MakeValidPng(64u * 1024u, (uint8_t)(i + 1));
    p.entryName = EntryName(i);
    CHECK(session.OfferPage(std::move(p)));
  }
  CHECK(session.HeldCount() > 0);
  auto cancelPoll = []() -> bool { return true; };
  auto res = session.Finalize(cancelPoll);
  CHECK(!res.ok);
  CHECK(res.cancelled);
  std::remove(path.c_str());
}

static void TestWriteFailureSession(const std::string &dir) {
  // Use /dev/full so a real fwrite fails with ENOSPC inside the pipeline.
  const std::string path = "/dev/full";
  ChapterCommitSession session;
  ChapterCommitSession::Config cfg;
  cfg.expectedPages = 2;
  cfg.writeBufferBytes = 16u * 1024u;
  cfg.maxReadyPages = 1;
  cfg.maxBufferedBytes = 1024u * 1024u;
  cfg.useWriterThread = false;
  cfg.clockMs = TestClockMs;
  CHECK(session.Begin(path, cfg));
  for (int i = 0; i < 2; ++i) {
    ReadyPage p;
    p.index = i;
    p.data = MakeValidPng(128u * 1024u, (uint8_t)(i + 3));
    p.entryName = EntryName(i);
    const bool offered = session.OfferPage(std::move(p));
    CHECK(offered);
    session.Poll();
    if (session.WriterFailed()) break;
  }
  auto res = session.Finalize(nullptr);
  CHECK(!res.ok);
  CHECK(std::string(res.failStage) == "write" || std::string(res.failStage) == "count" ||
        std::string(res.failStage) == "drain");
  if (std::string(res.failStage) == "write") {
    CHECK(res.failErrno == ENOSPC || res.failErrno == EIO);
  }
  CHECK(res.stats.entries == 0u || res.writtenPages < 2);
  (void)dir;
}

// Large pages through the threaded session with a small write buffer.
static void TestLargePagesSession(const std::string &dir) {
  const int kPages = 4;
  const std::string path = dir + "/r11b_bigl.cbz";
  ChapterCommitSession session;
  ChapterCommitSession::Config cfg;
  cfg.expectedPages = kPages;
  cfg.writeBufferBytes = 512u * 1024u;
  cfg.maxReadyPages = 2;
  cfg.maxBufferedBytes = 10u * 1024u * 1024u;
  cfg.useWriterThread = true;
  cfg.clockMs = TestClockMs;
  CHECK(session.Begin(path, cfg));
  std::vector<ManifestEntry> man;
  for (int i = kPages - 1; i >= 0; --i) {
    const size_t payload = 2u * 1024u * 1024u + (size_t)i * 131u;
    ReadyPage p;
    p.index = i;
    p.data = MakeValidPng(payload, (uint8_t)(i + 21));
    p.entryName = EntryName(i);
    CHECK(session.OfferPage(std::move(p)));
    ManifestEntry m = {EntryName(i), p.data.size()};
    // p.data was moved; recompute exact size: payload + 20.
    m.size = payload + 20u;
    man.push_back(m);
    session.Poll();
  }
  auto res = session.Finalize(nullptr);
  CHECK(res.ok);
  CHECK(res.writtenPages == kPages);
  CHECK(res.stats.entries == (uint32_t)kPages);
  CHECK(res.stats.writeBytes == res.stats.bytesWritten);
  CHECK(res.stats.maxWriteCallBytes <= 512u * 1024u);
  WriteManifest(path, man);
}

static void TestConcurrentQueueAndWriter(const std::string &dir) {
  const int kPages = 40;
  const size_t kBudget = 512u * 1024u;
  OrderedPageQueue q(2, kBudget);
  q.SetExpected(kPages);
  const std::string outCbz = dir + "/r11b_concurrent.cbz";
  fast_cbz::Writer writer(64u * 1024u, TestClockMs);
  CHECK(writer.Open(outCbz));
  std::atomic<int> writeCount{0};
  std::atomic<bool> orderOk{true};
  std::thread consumer([&]() {
    ReadyPage p;
    int expected = 0;
    while (q.PopWait(p)) {
      if (p.index != expected) {
        orderOk.store(false);
        q.Cancel("order mismatch");
        return;
      }
      if (!writer.AddStoredFile(p.entryName.c_str(), (const uint8_t *)p.data.data(), p.data.size())) {
        orderOk.store(false);
        q.Cancel("write failed");
        return;
      }
      ++expected;
      writeCount.fetch_add(1, std::memory_order_relaxed);
    }
  });
  auto produce = [&](int start, int step) {
    for (int i = start; i < kPages; i += step) {
      if ((i % 4) == 0)
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
      ReadyPage p;
      p.index = i;
      p.data = MakeValidPng(64u * 1024u + (size_t)(i * 113), (uint8_t)(i + 1));
      p.entryName = EntryName(i);
      CHECK(q.PushWait(std::move(p)));
    }
  };
  std::thread prod0(produce, 1, 2);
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
  CHECK(!q.Incomplete());
  CHECK(q.PeakCount() <= 3u);
  CHECK(q.PeakBytes() <= kBudget + 128u * 1024u);
  std::vector<ManifestEntry> man;
  for (int i = 0; i < kPages; ++i) {
    ManifestEntry m = {EntryName(i), 64u * 1024u + (size_t)(i * 113) + 20u};
    man.push_back(m);
  }
  WriteManifest(outCbz, man);

  // Oversized single page pass-through (head-of-line, must not deadlock).
  OrderedPageQueue oq(2, 128u * 1024u);
  oq.SetExpected(1);
  std::atomic<int> gotBig{0};
  std::thread c2([&]() {
    ReadyPage p;
    while (oq.PopWait(p)) {
      if (p.index == 0) CHECK(p.data.size() == 512u * 1024u);
      gotBig.fetch_add(1);
    }
  });
  ReadyPage big;
  big.index = 0;
  big.data.assign(512u * 1024u, 'Z');
  big.entryName = "0001.png";
  CHECK(oq.PushWait(std::move(big)));
  oq.Close();
  c2.join();
  CHECK(gotBig.load() == 1);

  // Cancellation while consumer waits.
  OrderedPageQueue cq(1, 128u * 1024u);
  std::atomic<bool> exited{false};
  std::thread cc([&]() {
    ReadyPage p;
    while (cq.PopWait(p)) {
    }
    exited.store(true);
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(10));
  cq.Cancel("user cancelled");
  ReadyPage late;
  late.index = 0;
  late.data = "late";
  CHECK(!cq.PushWait(std::move(late)));
  cc.join();
  CHECK(exited.load());
  CHECK(cq.IsCancelled());
  CHECK(cq.Error() == "user cancelled");
}

static void TestImageProbe() {
  std::string goodJpg = MakeValidJpeg(200000, 5);
  CHECK(m3::imageCompleteBytes((const uint8_t *)goodJpg.data(), goodJpg.size()));
  std::string goodPng = MakeValidPng(200000, 9);
  CHECK(m3::imageCompleteBytes((const uint8_t *)goodPng.data(), goodPng.size()));
  std::string badPng = goodPng.substr(0, goodPng.size() - 20);
  CHECK(!m3::imageCompleteBytes((const uint8_t *)badPng.data(), badPng.size()));
  std::string html = "<html><body>403 Forbidden</body></html>";
  CHECK(!m3::imageCompleteBytes((const uint8_t *)html.data(), html.size()));
  CHECK(!m3::imageCompleteBytes((const uint8_t *)"", 0));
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
  CHECK(newCfg.writeBufferBytes == 4u * 1024u * 1024u);
  CHECK(download_pipeline::PipelineConfig::ClampInFlight(3, false) == 1);
  CHECK(download_pipeline::PipelineConfig::ClampInFlight(3, true) == 2);
  CHECK(download_pipeline::IsTransientHttpStatus(429));
  CHECK(download_pipeline::IsTransientHttpStatus(503));
  CHECK(!download_pipeline::IsTransientHttpStatus(404));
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

int main(int argc, char **argv) {
  std::string dir = (argc > 1) ? argv[1] : "/tmp";
  TestCrc32Vectors();
  TestWriterCoalesce(dir);
  TestWriterStreamingAndErrors(dir);
  TestIntegrityHelper();
  TestMetricsExtended();
  TestQueueGapAndExpected();
  TestStagingNeverDrops();
  TestR11DroppedPagesRegression(dir);
  TestInlineOld3dsMode(dir);
  TestMissingPageFailsChapter(dir);
  TestCancelDuringDrain(dir);
  TestWriteFailureSession(dir);
  TestLargePagesSession(dir);
  TestConcurrentQueueAndWriter(dir);
  TestImageProbe();
  TestPipelinePolicies();
  std::printf("PASS: %d checks OK (R11B download engine)\n", g_pass.load());
  return 0;
}
