// R08F-FINAL F1 acceptance: a fallback network attempt that definitively fails
// must release inflight19 so a later Read retries instead of blocking forever.
#include "manga_online.h"
#include "manga_audit19.h"
#include "formats/cbz/cbz_types.h"

#include <curl/curl.h>
#include <3ds.h>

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
size_t discardBody(char *, size_t size, size_t n, void *) { return size * n; }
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
    if (!running) return true;
    int numfds = 0;
    curl_multi_wait(multi, nullptr, 0, 20, &numfds);
  }
  return false;
}
}  // namespace

int main() {
  const std::string base = envOrDie("FINAL_BASE");
  const std::string jpegPath = envOrDie("FINAL_JPEG");
  const std::string statsPath = envOrDie("FINAL_STATS");
  if (base.empty() || jpegPath.empty() || statsPath.empty()) return 2;
  const std::string chapter = base + "/chapter/flaky";
  const std::string image = base + "/img/flaky/p1.jpg";
  const size_t maxBytes = 4u * 1024u * 1024u;
  if (!manga_online::InitNetwork()) return 2;
  audit19::begin("final_flaky");
  manga_online::Prepare("Online - flaky.cbz", chapter, {image});

  std::string oversized = readFile(jpegPath);
  oversized.resize(4u * 1024u * 1024u + 512u * 1024u, '\0');
  CURL *handle = nullptr;
  CURLM *multi = nullptr;
  if (!initCompletedHandle(base, handle, multi)) return 2;
  manga_online::AdoptedTransferSource src;
  src.url = image;
  src.referer = chapter;
  src.body.swap(oversized);
  src.multi = multi;
  src.handle = handle;
  src.transferId = 888;
  src.started = osGetTime();
  if (!manga_online::AdoptTransfer(src)) return 2;

  CbzPageEntry entry;
  entry.path = image;
  entry.normalized_path = chapter;
  std::vector<unsigned char> out1, out2;
  const auto t0 = std::chrono::steady_clock::now();
  const bool ok1 = manga_online::Read(entry, &out1, maxBytes);
  const auto t1 = std::chrono::steady_clock::now();
  const bool ok2 = manga_online::Read(entry, &out2, maxBytes);
  const auto t2 = std::chrono::steady_clock::now();
  audit19::flushAll();
  const int requests = countLines(statsPath, "/img/flaky/p1.jpg");
  const long long firstMs =
      std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
  const long long secondMs =
      std::chrono::duration_cast<std::chrono::milliseconds>(t2 - t1).count();
  std::printf("flaky ok1=%d ok2=%d bytes1=%zu bytes2=%zu requests=%d "
              "first_ms=%lld second_ms=%lld\n",
              ok1 ? 1 : 0, ok2 ? 1 : 0, out1.size(), out2.size(), requests,
              firstMs, secondMs);
  if (ok1 || !ok2 || requests != 2 || out2.empty()) {
    std::printf("FAIL fallback failure guard release/retry\n");
    return 1;
  }
  std::printf("PASS failed fallback releases inflight19 and a later Read retries\n");
  return 0;
}
