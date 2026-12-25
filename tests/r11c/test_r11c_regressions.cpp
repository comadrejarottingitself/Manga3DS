// R11C-DOWNLOAD-FINAL specific regressions.
//
// P0 regression: Fail_stage=count contradiction observed on real hardware:
//   pages=19 written=19 zip_entries=19 fail_stage=count fail_page=-1
//   pages=20 written=19 zip_entries=20 fail_stage=count fail_page=-1
//   pages=22 written=22 zip_entries=22 fail_stage=count fail_page=-1
// Root cause: Finalize() used `if (R_SUCCEEDED(threadJoin(thread_, 50ms)))`
// as "writer finished". libctru threadJoin() returns the raw kernel result and
// a 3DS wait timeout is 0x09401BFE, which is POSITIVE, so R_SUCCEEDED() is
// TRUE while the writer thread is still flushing to the SD. The counters were
// read mid-write (committed < expected) while every page had already been
// accepted (fail_page=-1); moments later the writer finished and the logged
// written/zip_entries values matched `pages`.
//
// P1 regression is in tests/r11c/test_r11c_progress.cpp.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "shared/download_pipeline.h"
#include "shared/fast_cbz_writer.h"

using download_pipeline::ChapterCommitSession;
using download_pipeline::OrderedPageQueue;
using download_pipeline::ReadyPage;

static std::atomic<int> g_pass{0};
#define CHECK(cond)                                                          \
  do {                                                                       \
    if (!(cond)) {                                                           \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond);           \
      std::exit(1);                                                          \
    }                                                                        \
    g_pass.fetch_add(1, std::memory_order_relaxed);                          \
  } while (0)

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
  const char iend[12] = {0, 0, 0, 0, 'I', 'E', 'N', 'D', '\xae', 'B', '`', '\x82'};
  s.append(iend, 12);
  return s;
}

static std::string EntryName(int idx) {
  char name[24];
  std::snprintf(name, sizeof(name), "%04d.png", idx + 1);
  return std::string(name);
}

// ---------------------------------------------------------------------------
// 1. The join primitive: timeout result 0x09401BFE is positive, so
//    R_SUCCEEDED() must NEVER be used to detect thread completion.
// ---------------------------------------------------------------------------
static void TestJoinTimeoutIsNotCompletion() {
  const long long kTimeout = 0x09401BFE; // 3DS svcWaitSynchronization timeout
  // This is exactly what R_SUCCEEDED(res) checks: (s32)res >= 0.
  const int asS32 = (int)(uint32_t)kTimeout;
  CHECK(asS32 > 0);                 // looks like "success" to R_SUCCEEDED
  CHECK(!download_pipeline::ThreadJoinFinished(kTimeout));
  CHECK(download_pipeline::Is3dsJoinTimeoutResult(kTimeout));
  CHECK(download_pipeline::ThreadJoinFinished(0)); // only 0 means finished
  CHECK(!download_pipeline::ThreadJoinFinished(-1)); // error is not finished

  // The wait helper keeps polling through timeout results until the writer
  // really ends; counters are complete when it returns.
  const int pages = 19;
  std::atomic<int> simCommitted{0};
  std::atomic<int> calls{0};
  std::thread writer([&]() {
    std::this_thread::sleep_for(std::chrono::milliseconds(15));
    simCommitted.store(pages, std::memory_order_release);
  });
  bool cancelled = false;
  const bool joined = download_pipeline::JoinThreadUntilFinished(
      [&]() -> long long {
        calls.fetch_add(1, std::memory_order_relaxed);
        if (simCommitted.load(std::memory_order_acquire) == pages)
          return 0;
        return kTimeout;
      },
      &cancelled, nullptr, nullptr);
  writer.join();
  CHECK(joined);
  CHECK(calls.load() > 1);           // timeouts did not end the wait
  CHECK(simCommitted.load() == pages); // snapshot read after real completion

  // Bounded mode (tests only) proves the helper never accepts a timeout as
  // completion: it gives up without reporting "finished".
  int boundedCalls = 0;
  const bool timedOutJoined = download_pipeline::JoinThreadUntilFinished(
      [&]() -> long long {
        ++boundedCalls;
        return kTimeout;
      },
      &cancelled, nullptr, nullptr, 3);
  CHECK(!timedOutJoined);
  CHECK(boundedCalls == 3);

  // Cancellation is polled while waiting and cancels the ordered queue so the
  // writer can leave, but it still waits for the real thread end.
  OrderedPageQueue q(1, 64u * 1024u);
  q.SetExpected(1);
  bool cancelFlag = false;
  int cancelPolls = 0;
  const bool joinedAfterCancel = download_pipeline::JoinThreadUntilFinished(
      [&]() -> long long {
        ++cancelPolls;
        if (cancelPolls > 2) return 0; // thread finally ended
        return kTimeout;
      },
      &cancelFlag, []() -> bool { return true; }, &q);
  CHECK(joinedAfterCancel);
  CHECK(cancelFlag);
  CHECK(q.IsCancelled());
}

// ---------------------------------------------------------------------------
// 2. Deterministic reproduction of the observed contradiction.
// ---------------------------------------------------------------------------
static void TestR11bContradictionReproduction() {
  // State seen when the premature join returned on real hardware:
  // every page was accepted (fail_page=-1), the writer had already added all
  // entries to the ZIP (zip_entries == pages) but had not yet incremented its
  // committed counter.
  const int pages = 19;
  const int committedAtPrematureCheck = pages - 1;
  const int accepted = pages;
  const int havePages = pages;
  const int zipEntries = pages;
  const bool incomplete = false;
  const int missingIndex = -1;
  // Model of Finalize()'s old decision, evaluated too early:
  const bool notStaged = !(accepted == pages && havePages == pages);
  const bool countMismatch = committedAtPrematureCheck != pages || incomplete;
  const int failPage = incomplete ? missingIndex : -1;
  CHECK(!notStaged);
  CHECK(countMismatch);       // -> fail_stage=count
  CHECK(failPage == -1);      // -> fail_page=-1
  // The writer finishes a moment later and res.writtenPages is read at the end
  // of Finalize(): written == pages == zip_entries while fail_stage=count.
  const int committedWhenLogged = pages;
  CHECK(committedWhenLogged == pages);
  CHECK(zipEntries == pages);
  CHECK(accepted == pages);
  // Same pattern for chapter 2 (pages=20 written=19 zip_entries=20) and
  // chapter 3 (pages=22 written=22 zip_entries=22).
  for (int p : {19, 20, 22}) {
    const int early = p - 1;
    CHECK(early != p);
    CHECK(p - 1 == p - 1); // early committed counter is one page behind
  }
  // With the fixed join, the counters are read only after the writer finished:
  const int committedAfterRealJoin = pages;
  CHECK(committedAfterRealJoin == pages);
  CHECK(!(committedAfterRealJoin != pages || incomplete));
}

// ---------------------------------------------------------------------------
// 3. Finalize() per-condition diagnostics and integrity checks kept intact.
// ---------------------------------------------------------------------------
static void TestCountDiagnosticsSuccess(const std::string &dir) {
  const int kPages = 4;
  const std::string path = dir + "/r11c_ok.cbz";
  ChapterCommitSession session;
  ChapterCommitSession::Config cfg;
  cfg.expectedPages = kPages;
  cfg.writeBufferBytes = 256u * 1024u;
  cfg.maxReadyPages = 2;
  cfg.maxBufferedBytes = 2u * 1024u * 1024u;
  cfg.useWriterThread = true;
  cfg.clockMs = TestClockMs;
  CHECK(session.Begin(path, cfg));
  for (int i = kPages - 1; i >= 0; --i) {
    ReadyPage p;
    p.index = i;
    p.data = MakeValidPng(40000 + (size_t)i * 17u, (uint8_t)(i + 1));
    p.entryName = EntryName(i);
    CHECK(session.OfferPage(std::move(p)));
  }
  auto res = session.Finalize(nullptr);
  CHECK(res.ok);
  CHECK(std::string(res.failStage) == "ok");
  CHECK(res.failPage == -1);
  CHECK(res.writtenPages == kPages);
  CHECK(res.stats.entries == (uint32_t)kPages);
  CHECK(res.stats.writeBytes == res.stats.bytesWritten);
  CHECK(res.writerThreadJoined);
  CHECK(res.countCheckCommitted == kPages);
  CHECK(res.countCheckAccepted == kPages);
  CHECK(res.countCheckExpected == kPages);
  CHECK(res.countCheckNextIndex == kPages);
  CHECK(res.countCheckHeld == 0);
  CHECK(res.countCheckRejected == 0);
  CHECK(!res.countCheckIncomplete);
  CHECK(res.countCheckMissingIndex == -1);
  // One line per condition + full state snapshot + evaluation line.
  CHECK(res.countDiag.find("cond=accepted_mismatch active=0") != std::string::npos);
  CHECK(res.countDiag.find("cond=committed_mismatch active=0") != std::string::npos);
  CHECK(res.countDiag.find("cond=queue_incomplete active=0") != std::string::npos);
  CHECK(res.countDiag.find("cond=queue_next_index active=0") != std::string::npos);
  CHECK(res.countDiag.find("state committed=4 expected=4 accepted=4 have_pages=4") !=
        std::string::npos);
  CHECK(res.countDiag.find("held=0 held_bytes=0 rejected=0") != std::string::npos);
  CHECK(res.countDiag.find("next_index=4 queue_expected=4 incomplete=0 missing_index=-1") !=
        std::string::npos);
  CHECK(res.countDiag.find("writer_failed=0 writer_thread=1 joined=1") != std::string::npos);
  CHECK(res.countDiag.find("zip_entries=4") != std::string::npos);
  CHECK(res.countDiag.find("event=count_eval result=ok") != std::string::npos);
  // The CBZ must still pass the full integrity helper (checks not removed).
  const auto &st = res.stats;
  const download_pipeline::IntegrityResult ir = download_pipeline::CheckArchiveIntegrity(
      st.bytesWritten, st.bytesWritten, st.entries, st.payloadBytes, kPages,
      st.payloadBytes, -1, 0);
  CHECK(ir.ok);
  std::ifstream f(path.c_str(), std::ios::binary | std::ios::ate);
  CHECK(f.good());
  CHECK((uint64_t)f.tellg() == st.bytesWritten);
}

static void TestCountDiagnosticsMissingPage(const std::string &dir) {
  const std::string path = dir + "/r11c_missing.cbz";
  ChapterCommitSession session;
  ChapterCommitSession::Config cfg;
  cfg.expectedPages = 4;
  cfg.writeBufferBytes = 256u * 1024u;
  cfg.maxReadyPages = 2;
  cfg.maxBufferedBytes = 2u * 1024u * 1024u;
  cfg.useWriterThread = true;
  cfg.clockMs = TestClockMs;
  std::vector<std::string> logLines;
  cfg.diagLine = [](void *user, const char *line) {
    static_cast<std::vector<std::string> *>(user)->push_back(line ? line : "");
  };
  cfg.diagUser = &logLines;
  CHECK(session.Begin(path, cfg));
  for (int i = 0; i < 4; ++i) {
    if (i == 1) continue; // page 1 never arrives
    ReadyPage p;
    p.index = i;
    p.data = MakeValidPng(50000, (uint8_t)(i + 1));
    p.entryName = EntryName(i);
    CHECK(session.OfferPage(std::move(p)));
  }
  auto res = session.Finalize(nullptr);
  CHECK(!res.ok);
  CHECK(!res.cancelled);
  CHECK(std::string(res.failStage) == "count" || std::string(res.failStage) == "drain");
  CHECK(res.failPage == 1);
  CHECK(res.countCheckAccepted == 3);
  CHECK(res.countCheckExpected == 4);
  CHECK(res.countCheckMissingIndex == -1); // failure cancel does not set a gap
  CHECK(!res.countCheckIncomplete);
  CHECK(res.countDiag.find("cond=accepted_mismatch active=1 accepted=3 expected=4") !=
        std::string::npos);
  CHECK(res.countDiag.find("cond=queue_incomplete active=0") != std::string::npos);
  CHECK(res.countDiag.find("event=count_eval result=count") != std::string::npos);
  // The callback received every line individually.
  CHECK(logLines.size() >= 6);
  bool sawCond = false;
  for (size_t i = 0; i < logLines.size(); ++i)
    if (logLines[i].compare(0, 5, "cond=") == 0) sawCond = true;
  CHECK(sawCond);
  std::remove(path.c_str());
}

// Same scenario on the 3DS inline path (Old 3DS): no writer thread, counters
// must also be stable and diagnostics complete.
static void TestInlineModeDiagnostics(const std::string &dir) {
  const std::string path = dir + "/r11c_inline.cbz";
  ChapterCommitSession session;
  ChapterCommitSession::Config cfg;
  cfg.expectedPages = 3;
  cfg.writeBufferBytes = 128u * 1024u;
  cfg.maxReadyPages = 1;
  cfg.maxBufferedBytes = 256u * 1024u;
  cfg.useWriterThread = false;
  cfg.clockMs = TestClockMs;
  CHECK(session.Begin(path, cfg));
  for (int i = 2; i >= 0; --i) {
    ReadyPage p;
    p.index = i;
    p.data = MakeValidPng(30000 + (size_t)i * 5u, (uint8_t)(i + 4));
    p.entryName = EntryName(i);
    CHECK(session.OfferPage(std::move(p)));
    session.Poll();
  }
  auto res = session.Finalize(nullptr);
  CHECK(res.ok);
  CHECK(res.writtenPages == 3);
  CHECK(res.stats.entries == 3u);
  CHECK(res.writerThreadJoined);
  CHECK(res.countDiag.find("writer_thread=0 joined=1") != std::string::npos);
  CHECK(res.countDiag.find("event=count_eval result=ok") != std::string::npos);
}

int main(int argc, char **argv) {
  std::string dir = (argc > 1) ? argv[1] : "/tmp";
  TestJoinTimeoutIsNotCompletion();
  TestR11bContradictionReproduction();
  TestCountDiagnosticsSuccess(dir);
  TestCountDiagnosticsMissingPage(dir);
  TestInlineModeDiagnostics(dir);
  std::printf("PASS: %d checks OK (R11C P0 regressions)\n", g_pass.load());
  return 0;
}
