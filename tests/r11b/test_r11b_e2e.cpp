// R11B-DOWNLOAD-FINAL host end-to-end download test client (plain HTTP local).
// Exercises the real production flow: chapter resolve -> multi-connection
// persistent HTTP (1 or 2 connections) -> image validation -> ChapterCommitSession
// (ordered queue, staging, writer thread/inline writer) -> Finalize -> verify
// file size -> atomic-ish publish (.part -> .cbz). Exit codes:
//   0 success, 2 resolve failed, 3 page/http/validation failure,
//   4 cancelled, 5 writer/verify/publish failure.
// Usage: r11b_e2e <port> <basePath> <outCbz> <conns(1|2)> <cancelAfter(-1=off)>
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "manga_image_probe.h"
#include "shared/download_pipeline.h"

using download_pipeline::ChapterCommitSession;
using download_pipeline::ReadyPage;

static uint64_t NowMs() {
  using namespace std::chrono;
  return (uint64_t)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

struct HttpConn {
  int fd = -1;
  std::string host;
  int port = 0;

  bool Connect() {
    Close();
    struct addrinfo hints;
    std::memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo *res = nullptr;
    char portStr[16];
    std::snprintf(portStr, sizeof portStr, "%d", port);
    if (getaddrinfo(host.c_str(), portStr, &hints, &res) != 0 || !res) return false;
    int s = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (s < 0) { freeaddrinfo(res); return false; }
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    struct timeval tv;
    tv.tv_sec = 15; tv.tv_usec = 0;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    bool ok = connect(s, res->ai_addr, res->ai_addrlen) == 0;
    freeaddrinfo(res);
    if (!ok) { close(s); return false; }
    fd = s;
    return true;
  }

  void Close() {
    if (fd >= 0) { close(fd); fd = -1; }
  }

  bool SendAll(const char *data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
      ssize_t n = send(fd, data + sent, len - sent, MSG_NOSIGNAL);
      if (n <= 0) return false;
      sent += (size_t)n;
    }
    return true;
  }

  // Returns true if a complete HTTP response was received. On network error
  // returns false and closes the socket so the caller can retry on a new one.
  bool Get(const std::string &path, std::string &body, int &status, bool &keepAlive) {
    body.clear();
    status = 0;
    keepAlive = true;
    if (fd < 0 && !Connect()) return false;
    char req[1024];
    int rn = std::snprintf(req, sizeof req,
                           "GET %s HTTP/1.1\r\nHost: %s:%d\r\nConnection: keep-alive\r\n"
                           "User-Agent: Manga3DS-R11B-e2e\r\n\r\n",
                           path.c_str(), host.c_str(), port);
    if (rn <= 0 || !SendAll(req, (size_t)rn)) { Close(); return false; }
    std::string raw;
    raw.reserve(4096);
    char tmp[8192];
    size_t headerEnd = std::string::npos;
    while (headerEnd == std::string::npos) {
      ssize_t n = recv(fd, tmp, sizeof tmp, 0);
      if (n <= 0) { Close(); return false; }
      raw.append(tmp, (size_t)n);
      headerEnd = raw.find("\r\n\r\n");
      if (raw.size() > 65536) { Close(); return false; }
    }
    const std::string headers = raw.substr(0, headerEnd);
    const size_t firstLineEnd = headers.find("\r\n");
    const std::string statusLine = headers.substr(0, firstLineEnd);
    if (statusLine.rfind("HTTP/1.1 ", 0) != 0) { Close(); return false; }
    status = std::atoi(statusLine.c_str() + 9);
    long contentLength = -1;
    bool connClose = false;
    size_t pos = (firstLineEnd == std::string::npos) ? headers.size() : firstLineEnd + 2;
    while (pos < headers.size()) {
      size_t next = headers.find("\r\n", pos);
      std::string line = headers.substr(pos, next == std::string::npos ? std::string::npos : next - pos);
      const size_t colon = line.find(':');
      if (colon != std::string::npos) {
        std::string k = line.substr(0, colon);
        std::string v = line.substr(colon + 1);
        for (size_t i = 0; i < k.size(); ++i) k[i] = (char)std::tolower((unsigned char)k[i]);
        size_t vs = v.find_first_not_of(" \t");
        if (vs != std::string::npos) v = v.substr(vs);
        if (k == "content-length") contentLength = std::atol(v.c_str());
        if (k == "connection") {
          for (size_t i = 0; i < v.size(); ++i) v[i] = (char)std::tolower((unsigned char)v[i]);
          if (v.find("close") != std::string::npos) connClose = true;
        }
      }
      if (next == std::string::npos) break;
      pos = next + 2;
    }
    if (contentLength < 0) { Close(); return false; }
    std::string all = raw.substr(headerEnd + 4);
    all.reserve((size_t)contentLength);
    while ((long)all.size() < contentLength) {
      const size_t want = (size_t)(contentLength - (long)all.size());
      ssize_t n = recv(fd, tmp, want < sizeof tmp ? want : sizeof tmp, 0);
      if (n <= 0) { Close(); return false; }
      all.append(tmp, (size_t)n);
    }
    body.swap(all);
    keepAlive = !connClose;
    if (!keepAlive) Close();
    return true;
  }
};

int main(int argc, char **argv) {
  if (argc < 6) {
    std::fprintf(stderr, "usage: %s <port> <basePath> <outCbz> <conns> <cancelAfter>\n", argv[0]);
    return 64;
  }
  const int port = std::atoi(argv[1]);
  const std::string base = argv[2];
  const std::string outPath = argv[3];
  const int conns = std::atoi(argv[4]);
  const int cancelAfter = std::atoi(argv[5]);
  const int kMaxConns = (conns <= 1) ? 1 : 2;

  // 1. Resolve chapter page list.
  std::vector<std::string> pages;
  {
    HttpConn c;
    c.host = "127.0.0.1";
    c.port = port;
    std::string body;
    int status = 0;
    bool ka = false;
    if (!c.Get(base + "/chapter", body, status, ka) || status != 200) {
      std::fprintf(stderr, "resolve_failed status=%d\n", status);
      return 2;
    }
    size_t pos = 0;
    while (pos < body.size()) {
      size_t nl = body.find('\n', pos);
      std::string line = body.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
      if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
      if (!line.empty()) pages.push_back(line);
      if (nl == std::string::npos) break;
      pos = nl + 1;
    }
  }
  if (pages.empty()) {
    std::fprintf(stderr, "resolve_empty\n");
    return 2;
  }

  const std::string part = outPath + ".part";
  std::remove(part.c_str());
  ChapterCommitSession session;
  ChapterCommitSession::Config cfg;
  cfg.expectedPages = (int)pages.size();
  cfg.writeBufferBytes = 512u * 1024u;
  cfg.maxReadyPages = 4;
  cfg.maxBufferedBytes = 8u * 1024u * 1024u;
  cfg.useWriterThread = kMaxConns > 1;
  cfg.clockMs = NowMs;
  if (!session.Begin(part, cfg)) {
    std::fprintf(stderr, "session_open_failed errno=%d stage=%s\n", errno, session.FailStageNameNow());
    return 5;
  }

  std::mutex offerMutex;
  std::atomic<int> nextIdx{0};
  std::atomic<int> offeredCount{0};
  std::atomic<bool> failFlag{false};
  std::atomic<bool> cancelFlag{false};
  std::atomic<int> failPage{-1};
  std::atomic<int> failStatus{0};
  std::mutex errMutex;
  std::string failReason;
  std::atomic<int> retries{0};
  std::atomic<uint64_t> httpBytes{0};

  auto setFail = [&](const std::string &reason, int page, int status) {
    std::lock_guard<std::mutex> lk(errMutex);
    if (failReason.empty()) failReason = reason;
    failFlag.store(true, std::memory_order_release);
    failPage.store(page, std::memory_order_relaxed);
    failStatus.store(status, std::memory_order_relaxed);
  };

  auto worker = [&](int /*slot*/) {
    HttpConn conn;
    conn.host = "127.0.0.1";
    conn.port = port;
    for (;;) {
      if (failFlag.load(std::memory_order_acquire) || cancelFlag.load(std::memory_order_acquire))
        break;
      const int pg = nextIdx.fetch_add(1);
      if (pg >= (int)pages.size()) break;
      bool got = false;
      std::string body;
      int status = 0;
      bool transient = true;
      for (int attempt = 1; attempt <= 3 && !got; ++attempt) {
        if (failFlag.load() || cancelFlag.load()) break;
        std::string resp;
        int st = 0;
        bool ka = false;
        bool netOk = conn.Get(pages[(size_t)pg], resp, st, ka);
        if (!netOk) {
          transient = true;
          retries.fetch_add(1, std::memory_order_relaxed);
          std::this_thread::sleep_for(std::chrono::milliseconds(40 * attempt));
          continue;
        }
        if (st == 200 && !resp.empty()) {
          body.swap(resp);
          status = st;
          got = true;
          break;
        }
        if (st == 404 || st == 403 || st == 410) {
          transient = false;
          status = st;
          break;
        }
        transient = true;
        status = st;
        retries.fetch_add(1, std::memory_order_relaxed);
        std::this_thread::sleep_for(std::chrono::milliseconds(40 * attempt));
      }
      if (!got) {
        if (!cancelFlag.load()) {
          char buf[64];
          std::snprintf(buf, sizeof buf, "http_error status=%d transient=%d", status, transient ? 1 : 0);
          setFail(buf, pg, status);
        }
        break;
      }
      const uint64_t t0 = NowMs();
      const bool valid = m3::imageCompleteBytes((const uint8_t *)body.data(), body.size());
      if (!valid) {
        setFail("invalid_image", pg, status);
        break;
      }
      httpBytes.fetch_add(body.size(), std::memory_order_relaxed);
      const bool jpg = body.size() >= 3 && (uint8_t)body[0] == 0xFF && (uint8_t)body[1] == 0xD8;
      char name[24];
      std::snprintf(name, sizeof name, "%04d.%s", pg + 1, jpg ? "jpg" : "png");
      ReadyPage rp;
      rp.index = pg;
      rp.data.swap(body);
      rp.entryName = name;
      rp.httpStatus = status;
      rp.netWallMs = NowMs() - t0;
      rp.enqueuedAtMs = NowMs();

      bool accepted = false;
      {
        std::lock_guard<std::mutex> lk(offerMutex);
        if (session.WriterFailed()) {
          setFail("writer_failed", pg, 0);
        } else if (!session.OfferPage(std::move(rp))) {
          setFail("offer_rejected", pg, 0);
        } else {
          accepted = true;
          const int done = offeredCount.fetch_add(1, std::memory_order_acq_rel) + 1;
          if (cancelAfter >= 0 && done >= cancelAfter)
            cancelFlag.store(true, std::memory_order_release);
          session.Poll();
        }
      }
      (void)accepted;
      if (failFlag.load()) break;
    }
    conn.Close();
  };

  std::vector<std::thread> threads;
  for (int i = 0; i < kMaxConns; ++i) threads.emplace_back(worker, i);
  for (auto &t : threads) t.join();

  if (cancelFlag.load() && !failFlag.load()) {
    session.Abort();
    std::remove(part.c_str());
    std::fprintf(stderr, "cancelled after=%d\n", offeredCount.load());
    return 4;
  }
  if (failFlag.load()) {
    session.Abort();
    std::remove(part.c_str());
    std::fprintf(stderr, "failed page=%d status=%d reason=%s\n", failPage.load(), failStatus.load(),
                 failReason.c_str());
    return 3;
  }

  auto res = session.Finalize(nullptr);
  if (!res.ok) {
    std::remove(part.c_str());
    std::fprintf(stderr, "finalize_failed stage=%s errno=%d page=%d written=%d/%d\n",
                 res.failStage ? res.failStage : "?", res.failErrno, res.failPage, res.writtenPages,
                 (int)pages.size());
    return 5;
  }
  struct stat st;
  std::memset(&st, 0, sizeof st);
  if (stat(part.c_str(), &st) != 0 || (uint64_t)st.st_size != res.stats.bytesWritten) {
    std::remove(part.c_str());
    std::fprintf(stderr, "published_size_mismatch size=%lld expected=%llu\n",
                 (long long)st.st_size, (unsigned long long)res.stats.bytesWritten);
    return 5;
  }
  std::remove(outPath.c_str());
  if (std::rename(part.c_str(), outPath.c_str()) != 0) {
    std::remove(part.c_str());
    std::fprintf(stderr, "rename_failed errno=%d\n", errno);
    return 5;
  }
  std::printf("E2E ok pages=%d written=%d bytes=%llu zip_bytes=%llu entries=%u write_calls=%u "
              "max_write_call=%llu seeks=%u retries=%d conns=%d mode=%s\n",
              (int)pages.size(), res.writtenPages, (unsigned long long)httpBytes.load(),
              (unsigned long long)res.stats.bytesWritten, res.stats.entries, res.stats.writeCalls,
              (unsigned long long)res.stats.maxWriteCallBytes, res.stats.seeks, retries.load(),
              kMaxConns, cfg.useWriterThread ? "threaded" : "inline");
  return 0;
}
