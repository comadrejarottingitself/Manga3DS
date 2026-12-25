// R08F2C OPENCODE concurrency regression: manga_online::Read fallback after a
// failed adopted speculative transfer must still deduplicate concurrent reads.
//
// Setup:
//  1. Prepare a chapter with one HTTPS page URL.
//  2. Publish an adopted Transfer19 whose body is a valid JPEG larger than the
//     caller's max_bytes (4 MiB), using a completed curl easy/multi pair.
//  3. Thread A calls Read(); FinishAdopted rejects the adopted body by limit,
//     logs prediction_fallback, and starts the ordinary network request.
//  4. Once the server sees that fallback request, Thread B calls Read() for the
//     same page while A's network transfer is still in flight.
//
// Correct behavior: B waits on inflight19 / cache, total image HTTP requests=1.
// Current R08F2C defect: A never acquires inflight19 in the fallback path, so B
// starts a second concurrent download, total image HTTP requests=2.
#include "manga_online.h"
#include "manga_audit19.h"
#include "formats/cbz/cbz_types.h"

#include <curl/curl.h>
#include <3ds.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

namespace {
std::string envOrDie(const char *name) {
  const char *v = std::getenv(name);
  if (!v || !*v) {
    std::fprintf(stderr, "missing env %s\n", name);
    return std::string();
  }
  return v;
}

std::string readFile(const std::string &path) {
  std::ifstream in(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
}

int countLines(const std::string &path, const std::string &needle) {
  std::ifstream in(path);
  std::string line;
  int count = 0;
  while (std::getline(in, line))
    if (line == needle) ++count;
  return count;
}

bool waitPath(const std::string &stats, const std::string &path, int timeoutMs) {
  using namespace std::chrono;
  const auto deadline = steady_clock::now() + milliseconds(timeoutMs);
  while (steady_clock::now() < deadline) {
    if (countLines(stats, path) >= 1) return true;
    std::this_thread::sleep_for(milliseconds(5));
  }
  return false;
}

size_t discardBody(char *, size_t size, size_t n, void *) {
  return size * n;
}

bool initCompletedHandle(const std::string &base, CURL *&handle, CURLM *&multi) {
  handle = curl_easy_init();
  multi = curl_multi_init();
  if (!handle || !multi) return false;
  const std::string warm = base + "/warm";
  curl_easy_setopt(handle, CURLOPT_URL, warm.c_str());
  curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, discardBody);
  curl_easy_setopt(handle, CURLOPT_CAINFO, "romfs:/ca.pem");
  curl_easy_setopt(handle, CURLOPT_PROTOCOLS_STR, "https");
  curl_easy_setopt(handle, CURLOPT_REDIR_PROTOCOLS_STR, "https");
  curl_easy_setopt(handle, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(handle, CURLOPT_TIMEOUT, 5L);
  if (curl_multi_add_handle(multi, handle) != CURLM_OK) return false;
  for (int i = 0; i < 500; ++i) {
    int running = 0;
    if (curl_multi_perform(multi, &running) != CURLM_OK) return false;
    if (!running) return true;  // leave CURLMSG_DONE pending for FinishAdopted
    int numfds = 0;
    curl_multi_wait(multi, nullptr, 0, 20, &numfds);
  }
  return false;
}
}  // namespace

int main() {
  const std::string base = envOrDie("DEDUP_BASE");
  const std::string jpegPath = envOrDie("DEDUP_JPEG");
  const std::string statsPath = envOrDie("DEDUP_STATS");
  if (base.empty() || jpegPath.empty() || statsPath.empty()) return 2;

  const std::string chapter = base + "/chapter/slowdedup";
  const std::string image = base + "/img/slowdedup/p1.jpg";
  const size_t maxBytes = 4u * 1024u * 1024u;

  if (!manga_online::InitNetwork()) {
    std::fprintf(stderr, "InitNetwork failed\n");
    return 2;
  }
  audit19::begin("opencode_dedup");
  manga_online::Prepare("Online - dedup.cbz", chapter, {image});

  // Valid JPEG header + trailing pad so FinishAdopted sees a real image whose
  // size exceeds the caller limit, forcing the ordinary fallback path.
  std::string oversized = readFile(jpegPath);
  if (oversized.size() < 4) {
    std::fprintf(stderr, "fixture JPEG missing/short\n");
    return 2;
  }
  oversized.resize(4u * 1024u * 1024u + 512u * 1024u, '\0');

  CURL *handle = nullptr;
  CURLM *multi = nullptr;
  if (!initCompletedHandle(base, handle, multi)) {
    std::fprintf(stderr, "warm transfer setup failed\n");
    return 2;
  }
  manga_online::AdoptedTransferSource src;
  src.url = image;
  src.referer = chapter;
  src.body.swap(oversized);
  src.multi = multi;
  src.handle = handle;
  src.transferId = 777;
  src.started = osGetTime();
  if (!manga_online::AdoptTransfer(src)) {
    std::fprintf(stderr, "AdoptTransfer failed\n");
    return 2;
  }

  CbzPageEntry entry;
  entry.path = image;
  entry.normalized_path = chapter;

  std::vector<unsigned char> outA, outB;
  bool okA = false, okB = false;
  std::thread a([&] {
    okA = manga_online::Read(entry, &outA, maxBytes);
  });

  const bool fallbackStarted = waitPath(statsPath, "/img/slowdedup/p1.jpg", 5000);
  std::this_thread::sleep_for(std::chrono::milliseconds(120));
  std::thread b([&] {
    okB = manga_online::Read(entry, &outB, maxBytes);
  });
  a.join();
  b.join();

  audit19::flushAll();
  const int imageRequests = countLines(statsPath, "/img/slowdedup/p1.jpg");
  const std::string httpLog = readFile("sdmc:/3ds/manga3ds/r07_http.log");
  const bool sawFallback = httpLog.find("prediction_fallback") != std::string::npos;
  std::printf("dedup fallback_started=%d saw_prediction_fallback=%d okA=%d okB=%d "
              "bytesA=%zu bytesB=%zu image_requests=%d expected=1\n",
              fallbackStarted ? 1 : 0, sawFallback ? 1 : 0, okA ? 1 : 0,
              okB ? 1 : 0, outA.size(), outB.size(), imageRequests);

  if (!fallbackStarted || !sawFallback || !okA || !okB) {
    std::printf("FAIL setup or reads (fallback not exercised as intended)\n");
    return 2;
  }
  if (imageRequests != 1) {
    std::printf("FAIL concurrent Read after prediction_fallback issued %d "
                "network downloads (expected 1; duplicate download reproduced)\n",
                imageRequests);
    return 1;
  }
  std::printf("PASS adopted-failure fallback deduplicates concurrent Reads\n");
  return 0;
}
