// R08F2-ANTIGRAVITY host benchmark + adversarial test for shared libcurl infrastructure.
// Uses a local loopback HTTP server (no external network, reproducible).
#include <arpa/inet.h>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <curl/curl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>
#include <algorithm>
#include <sys/resource.h>
#include "manga_net_metrics.h"

static uint64_t nowUs() {
  return (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count();
}

static size_t writeCb(char *ptr, size_t sz, size_t nm, void *ud) {
  auto *s = static_cast<std::string*>(ud);
  s->append(ptr, sz * nm);
  return sz * nm;
}

struct LoopbackServer {
  int listenFd = -1;
  int port = 0;
  std::atomic<bool> stop{false};
  std::atomic<uint64_t> acceptedConns{0};
  std::atomic<uint64_t> servedReqs{0};
  std::atomic<uint64_t> lastPostBytes{0};
  std::thread th;

  bool start() {
    listenFd = socket(AF_INET, SOCK_STREAM, 0);
    if (listenFd < 0) return false;
    int opt = 1;
    setsockopt(listenFd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    if (bind(listenFd, (sockaddr*)&addr, sizeof(addr)) != 0) return false;
    socklen_t len = sizeof(addr);
    if (getsockname(listenFd, (sockaddr*)&addr, &len) != 0) return false;
    port = ntohs(addr.sin_port);
    if (listen(listenFd, 64) != 0) return false;
    th = std::thread([this]() { run(); });
    return true;
  }

  void shutdown() {
    stop.store(true);
    if (listenFd >= 0) {
      ::shutdown(listenFd, SHUT_RDWR);
      close(listenFd);
      listenFd = -1;
    }
    if (th.joinable()) th.join();
  }

  ~LoopbackServer() { shutdown(); }

  void handleClient(int fd) {
    acceptedConns.fetch_add(1);
    // R08F2B: without TCP_NODELAY the keep-alive loopback benchmark measured
    // ~40 ms delayed-ACK per response, not libcurl cost.
    int nodelay = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));
    timeval tv{1, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    std::string buf;
    char tmp[4096];
    while (!stop.load()) {
      size_t hdrEnd = buf.find("\r\n\r\n");
      while (hdrEnd == std::string::npos) {
        ssize_t n = recv(fd, tmp, sizeof(tmp), 0);
        if (n <= 0) { close(fd); return; }
        buf.append(tmp, (size_t)n);
        hdrEnd = buf.find("\r\n\r\n");
      }
      std::string hdr = buf.substr(0, hdrEnd);
      size_t bodyStart = hdrEnd + 4;
      size_t cl = 0;
      size_t clPos = hdr.find("Content-Length:");
      if (clPos == std::string::npos) clPos = hdr.find("content-length:");
      if (clPos != std::string::npos) {
        cl = (size_t)std::strtoul(hdr.c_str() + clPos + 15, nullptr, 10);
      }
      while (buf.size() < bodyStart + cl) {
        ssize_t n = recv(fd, tmp, sizeof(tmp), 0);
        if (n <= 0) { close(fd); return; }
        buf.append(tmp, (size_t)n);
      }
      std::string reqLine = hdr.substr(0, hdr.find("\r\n"));
      std::string postBody = buf.substr(bodyStart, cl);
      buf.erase(0, bodyStart + cl);
      servedReqs.fetch_add(1);
      if (cl > 0) lastPostBytes.store(cl);

      int code = 200;
      const char *statusText = "OK";
      std::string body;
      bool keepAlive = true;

      if (reqLine.find("/403") != std::string::npos) { code = 403; statusText = "Forbidden"; body = "denied"; }
      else if (reqLine.find("/404") != std::string::npos) { code = 404; statusText = "Not Found"; body = "missing"; }
      else if (reqLine.find("/429") != std::string::npos) { code = 429; statusText = "Too Many Requests"; body = "limit"; }
      else if (reqLine.find("/500") != std::string::npos) { code = 500; statusText = "Internal Server Error"; body = "err"; }
      else if (reqLine.find("/slow") != std::string::npos) {
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        body = "slow_ok";
      } else if (reqLine.find("/large") != std::string::npos) {
        body.assign(262144, 'A');
      } else if (reqLine.find("/redir") != std::string::npos) {
        std::string r = "HTTP/1.1 302 Found\r\nLocation: /ok\r\nContent-Length: 0\r\nConnection: keep-alive\r\n\r\n";
        send(fd, r.data(), r.size(), MSG_NOSIGNAL);
        continue;
      }       else if (reqLine.find("/post") != std::string::npos) {
        body = postBody;
      } else if (reqLine.find("/partial") != std::string::npos) {
        // Declared length larger than what is sent, then close: partial file.
        const char *ph = "HTTP/1.1 200 OK\r\nContent-Length: 4096\r\nConnection: close\r\n\r\n";
        send(fd, ph, std::strlen(ph), MSG_NOSIGNAL);
        send(fd, "partial-data", 12, MSG_NOSIGNAL);
        break;
      } else {
        body.assign(1024, 'x');
      }

      if (hdr.find("Connection: close") != std::string::npos) keepAlive = false;
      char outHdr[256];
      int hl = snprintf(outHdr, sizeof(outHdr),
          "HTTP/1.1 %d %s\r\nContent-Length: %zu\r\nConnection: %s\r\n\r\n",
          code, statusText, body.size(), keepAlive ? "keep-alive" : "close");
      send(fd, outHdr, (size_t)hl, MSG_NOSIGNAL);
      if (!body.empty()) send(fd, body.data(), body.size(), MSG_NOSIGNAL);
      if (!keepAlive) break;
    }
    close(fd);
  }

  void run() {
    std::vector<std::thread> workers;
    while (!stop.load()) {
      sockaddr_in cli{};
      socklen_t len = sizeof(cli);
      int fd = accept(listenFd, (sockaddr*)&cli, &len);
      if (fd < 0) {
        if (stop.load()) break;
        continue;
      }
      workers.emplace_back([this, fd]() { handleClient(fd); });
    }
    for (auto &w : workers) if (w.joinable()) w.join();
  }
};

struct Stats {
  double medUs = 0, p95Us = 0, maxUs = 0;
  uint64_t newConns = 0, reusedConns = 0, reqs = 0, bytes = 0;
};

static Stats calcStats(std::vector<double> &v, const manga_net::Snapshot &s) {
  std::sort(v.begin(), v.end());
  Stats st;
  if (!v.empty()) {
    st.medUs = v[v.size() / 2];
    size_t p95 = (size_t)std::min<double>((double)(v.size() - 1), std::ceil(0.95 * v.size()) - 1);
    st.p95Us = v[p95];
    st.maxUs = v.back();
  }
  st.newConns = s.newConns;
  st.reusedConns = s.reusedConns;
  st.reqs = s.requests;
  st.bytes = s.bytes;
  return st;
}

static void drainMulti(CURLM *m, const std::string &bodyRef, bool &done, CURLcode &rc,
                       long &status, long &conns, long &redirs,
                       double &dns, double &tcp, double &tls, double &first, double &total) {
  int running = 0;
  do {
    curl_multi_perform(m, &running);
    if (running) {
      int numfds = 0;
      curl_multi_wait(m, nullptr, 0, 10, &numfds);
    }
    int pending = 0;
    while (CURLMsg *msg = curl_multi_info_read(m, &pending)) {
      if (msg->msg == CURLMSG_DONE) {
        done = true;
        rc = msg->data.result;
        CURL *h = msg->easy_handle;
        curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &status);
        curl_easy_getinfo(h, CURLINFO_NUM_CONNECTS, &conns);
        curl_easy_getinfo(h, CURLINFO_REDIRECT_COUNT, &redirs);
        curl_easy_getinfo(h, CURLINFO_NAMELOOKUP_TIME, &dns);
        curl_easy_getinfo(h, CURLINFO_CONNECT_TIME, &tcp);
        curl_easy_getinfo(h, CURLINFO_APPCONNECT_TIME, &tls);
        curl_easy_getinfo(h, CURLINFO_STARTTRANSFER_TIME, &first);
        curl_easy_getinfo(h, CURLINFO_TOTAL_TIME, &total);
        (void)bodyRef;
      }
    }
  } while (!done);
}

static Stats benchSequential(const std::string &url, int iters, bool persistentPool) {
  manga_net::Reset();
  std::vector<double> lat;
  lat.reserve((size_t)iters);
  CURLM *pool = persistentPool ? curl_multi_init() : nullptr;
  if (pool) curl_multi_setopt(pool, CURLMOPT_MAXCONNECTS, 4L);

  for (int i = 0; i < iters; ++i) {
    CURLM *m = persistentPool ? pool : curl_multi_init();
    CURL *h = curl_easy_init();
    std::string body;
    curl_easy_setopt(h, CURLOPT_URL, url.c_str());
    curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, writeCb);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(h, CURLOPT_BUFFERSIZE, 65536L);
    curl_easy_setopt(h, CURLOPT_DNS_CACHE_TIMEOUT, 300L);
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    const uint64_t t0 = nowUs();
    curl_multi_add_handle(m, h);
    bool done = false; CURLcode rc = CURLE_OK; long status = 0, conns = 0, redirs = 0;
    double dns = 0, tcp = 0, tls = 0, first = 0, total = 0;
    drainMulti(m, body, done, rc, status, conns, redirs, dns, tcp, tls, first, total);
    const uint64_t t1 = nowUs();
    assert(rc == CURLE_OK && status == 200);
    lat.push_back((double)(t1 - t0));
    manga_net::RecordHttp((uint64_t)body.size(), conns, redirs, false, false,
        long(dns*1000), long(tcp*1000), long(tls*1000), long(first*1000), long(total*1000));
    curl_multi_remove_handle(m, h);
    curl_easy_cleanup(h);
    if (!persistentPool) curl_multi_cleanup(m);
  }
  if (pool) curl_multi_cleanup(pool);
  return calcStats(lat, manga_net::Read());
}

static Stats benchCovers3(const std::string &url, int waves, bool sharedPool) {
  manga_net::Reset();
  std::vector<double> lat;
  lat.reserve((size_t)waves);
  CURLM *shared = sharedPool ? curl_multi_init() : nullptr;
  if (shared) curl_multi_setopt(shared, CURLMOPT_MAXCONNECTS, 6L);
  CURLM *sep[3] = {nullptr, nullptr, nullptr};
  if (!sharedPool) for (int k = 0; k < 3; ++k) sep[k] = curl_multi_init();

  for (int w = 0; w < waves; ++w) {
    CURL *h[3]; std::string b[3];
    const uint64_t t0 = nowUs();
    for (int k = 0; k < 3; ++k) {
      h[k] = curl_easy_init();
      curl_easy_setopt(h[k], CURLOPT_URL, url.c_str());
      curl_easy_setopt(h[k], CURLOPT_WRITEFUNCTION, writeCb);
      curl_easy_setopt(h[k], CURLOPT_WRITEDATA, &b[k]);
      curl_easy_setopt(h[k], CURLOPT_NOSIGNAL, 1L);
      curl_multi_add_handle(sharedPool ? shared : sep[k], h[k]);
    }
    int doneCount = 0;
    while (doneCount < 3) {
      if (sharedPool) {
        int running = 0;
        curl_multi_perform(shared, &running);
        int pending = 0;
        while (CURLMsg *msg = curl_multi_info_read(shared, &pending)) {
          if (msg->msg == CURLMSG_DONE) {
            long conns = 0, redirs = 0;
            curl_easy_getinfo(msg->easy_handle, CURLINFO_NUM_CONNECTS, &conns);
            curl_easy_getinfo(msg->easy_handle, CURLINFO_REDIRECT_COUNT, &redirs);
            manga_net::RecordHttp(1024, conns, redirs, false, false, 0, 0, 0, 0, 0);
            ++doneCount;
          }
        }
        if (doneCount < 3) { int nf = 0; curl_multi_wait(shared, nullptr, 0, 5, &nf); }
      } else {
        for (int k = 0; k < 3; ++k) {
          int running = 0;
          curl_multi_perform(sep[k], &running);
          int pending = 0;
          while (CURLMsg *msg = curl_multi_info_read(sep[k], &pending)) {
            if (msg->msg == CURLMSG_DONE) {
              long conns = 0, redirs = 0;
              curl_easy_getinfo(msg->easy_handle, CURLINFO_NUM_CONNECTS, &conns);
              curl_easy_getinfo(msg->easy_handle, CURLINFO_REDIRECT_COUNT, &redirs);
              manga_net::RecordHttp(1024, conns, redirs, false, false, 0, 0, 0, 0, 0);
              ++doneCount;
            }
          }
        }
      }
    }
    const uint64_t t1 = nowUs();
    lat.push_back((double)(t1 - t0));
    for (int k = 0; k < 3; ++k) {
      curl_multi_remove_handle(sharedPool ? shared : sep[k], h[k]);
      curl_easy_cleanup(h[k]);
    }
  }
  if (sharedPool) curl_multi_cleanup(shared);
  else for (int k = 0; k < 3; ++k) curl_multi_cleanup(sep[k]);
  return calcStats(lat, manga_net::Read());
}

int main() {
  curl_global_init(CURL_GLOBAL_DEFAULT);
  LoopbackServer srv;
  assert(srv.start());
  const std::string base = "http://127.0.0.1:" + std::to_string(srv.port);

  // 1. Sequential cold CURLM (R08F1 search pattern) vs persistent CURLM (R08F2)
  srv.acceptedConns.store(0);
  auto seqCold = benchSequential(base + "/ok", 20, false);
  uint64_t coldSrvConns = srv.acceptedConns.load();

  srv.acceptedConns.store(0);
  auto seqWarm = benchSequential(base + "/ok", 20, true);
  uint64_t warmSrvConns = srv.acceptedConns.load();
  assert(warmSrvConns == 1);
  assert(seqWarm.reusedConns == 19);

  // 2. 3 concurrent cover loaders: separate CURLM vs shared CURLM
  srv.acceptedConns.store(0);
  auto covSep = benchCovers3(base + "/ok", 10, false);
  uint64_t sepSrvConns = srv.acceptedConns.load();
  srv.acceptedConns.store(0);
  auto covShared = benchCovers3(base + "/ok", 10, true);
  uint64_t sharedSrvConns = srv.acceptedConns.load();
  assert(sharedSrvConns <= sepSrvConns);

  // 3. Large payload (256 KiB)
  auto large = benchSequential(base + "/large", 5, true);
  assert(large.bytes == 5u * 262144u);

  // 4. Redirect handling
  auto redir = benchSequential(base + "/redir", 1, true);
  (void)redir;
  {
    CURL *h = curl_easy_init();
    std::string b;
    curl_easy_setopt(h, CURLOPT_URL, (base + "/redir").c_str());
    curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, writeCb);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &b);
    CURLcode rc = curl_easy_perform(h);
    long rcnt = 0; curl_easy_getinfo(h, CURLINFO_REDIRECT_COUNT, &rcnt);
    assert(rc == CURLE_OK && rcnt == 1);
    curl_easy_cleanup(h);
  }

  // 5. POST body persistence (validates fix for InManga dangling stack pointer)
  {
    CURLM *m = curl_multi_init();
    CURL *h = curl_easy_init();
    std::string postPayload = "{\"filter\":{\"name\":\"one piece\"}}";
    std::string resp;
    curl_easy_setopt(h, CURLOPT_URL, (base + "/post").c_str());
    curl_easy_setopt(h, CURLOPT_POST, 1L);
    curl_easy_setopt(h, CURLOPT_POSTFIELDS, postPayload.c_str());
    curl_easy_setopt(h, CURLOPT_POSTFIELDSIZE, (long)postPayload.size());
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, writeCb);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &resp);
    curl_multi_add_handle(m, h);
    bool done = false; CURLcode rc = CURLE_OK; long status = 0, conns = 0, redirs = 0;
    double dns = 0, tcp = 0, tls = 0, first = 0, total = 0;
    drainMulti(m, resp, done, rc, status, conns, redirs, dns, tcp, tls, first, total);
    assert(rc == CURLE_OK && status == 200 && resp == postPayload);
    curl_multi_remove_handle(m, h);
    curl_easy_cleanup(h);
    curl_multi_cleanup(m);
  }

  // 6. Adversarial HTTP status codes (403, 404, 429, 500)
  for (const char *path : {"/403", "/404", "/429", "/500"}) {
    CURL *h = curl_easy_init();
    std::string b;
    curl_easy_setopt(h, CURLOPT_URL, (base + path).c_str());
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, writeCb);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &b);
    CURLcode rc = curl_easy_perform(h);
    long status = 0; curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &status);
    assert(rc == CURLE_OK);
    assert(status == std::atoi(path + 1));
    curl_easy_cleanup(h);
  }

  // 7. Adversarial slow timeout
  {
    CURL *h = curl_easy_init();
    std::string b;
    curl_easy_setopt(h, CURLOPT_URL, (base + "/slow").c_str());
    curl_easy_setopt(h, CURLOPT_TIMEOUT_MS, 80L);
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, writeCb);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &b);
    CURLcode rc = curl_easy_perform(h);
    assert(rc == CURLE_OPERATION_TIMEDOUT);
    curl_easy_cleanup(h);
  }

  // 8. Adversarial connection refused
  {
    CURL *h = curl_easy_init();
    std::string b;
    curl_easy_setopt(h, CURLOPT_URL, "http://127.0.0.1:1/");
    curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT_MS, 200L);
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, writeCb);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &b);
    CURLcode rc = curl_easy_perform(h);
    assert(rc != CURLE_OK);
    curl_easy_cleanup(h);
  }

  // 8b. R08F2B adversarial: DNS failure and partial transfer
  {
    CURL *h = curl_easy_init();
    std::string b;
    curl_easy_setopt(h, CURLOPT_URL, "http://manga3ds-no-such-host.invalid/page");
    curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT_MS, 500L);
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, writeCb);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &b);
    CURLcode rc = curl_easy_perform(h);
    assert(rc == CURLE_COULDNT_RESOLVE_HOST);
    long conns = -1; curl_easy_getinfo(h, CURLINFO_NUM_CONNECTS, &conns);
    assert(conns <= 0);
    // R08F2B: a failure before connecting must not be counted as "reused".
    manga_net::Reset();
    manga_net::RecordHttp(0, conns, 0, false, false, 0, 0, 0, 0, 0,
                          rc == CURLE_OK);
    auto fs = manga_net::Read();
    assert(fs.reusedConns == 0 && fs.failures == 1);
    curl_easy_cleanup(h);
  }
  {
    CURL *h = curl_easy_init();
    std::string b;
    curl_easy_setopt(h, CURLOPT_URL, (base + "/partial").c_str());
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, writeCb);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &b);
    CURLcode rc = curl_easy_perform(h);
    assert(rc == CURLE_PARTIAL_FILE);
    curl_easy_cleanup(h);
  }

  // 9. Metrics sanity check
  manga_net::Reset();
  manga_net::RecordHttp(100, 1, 0, false, false, 10, 20, 30, 40, 60);
  manga_net::RecordHttp(200, 0, 1, false, true, 0, 0, 0, 15, 25);
  manga_net::RecordParse(7);
  manga_net::RecordQueueWait(12);
  manga_net::RecordDedupWait();
  manga_net::RecordDedupHit();
  auto snap = manga_net::Read();
  assert(snap.requests == 2 && snap.bytes == 300);
  assert(snap.newConns == 1 && snap.reusedConns == 1);
  assert(snap.redirects == 1 && snap.retries == 1);
  assert(snap.dnsMsTotal == 10 && snap.tcpMsTotal == 20 && snap.tlsMsTotal == 30);
  assert(snap.ttfbMsTotal == 55 && snap.transferMsTotal == 30 && snap.totalMsTotal == 85);
  assert(snap.parseMsTotal == 7 && snap.queueWaitMsTotal == 12);
  assert(snap.dedupWaits == 1 && snap.dedupHits == 1);

  printf("BENCH seq_cold  med=%.1fus p95=%.1fus max=%.1fus new=%lu reused=%lu srv_conns=%lu\n",
         seqCold.medUs, seqCold.p95Us, seqCold.maxUs,
         (unsigned long)seqCold.newConns, (unsigned long)seqCold.reusedConns, (unsigned long)coldSrvConns);
  printf("BENCH seq_warm  med=%.1fus p95=%.1fus max=%.1fus new=%lu reused=%lu srv_conns=%lu\n",
         seqWarm.medUs, seqWarm.p95Us, seqWarm.maxUs,
         (unsigned long)seqWarm.newConns, (unsigned long)seqWarm.reusedConns, (unsigned long)warmSrvConns);
  printf("BENCH cov_sep   med=%.1fus p95=%.1fus max=%.1fus new=%lu reused=%lu srv_conns=%lu\n",
         covSep.medUs, covSep.p95Us, covSep.maxUs,
         (unsigned long)covSep.newConns, (unsigned long)covSep.reusedConns, (unsigned long)sepSrvConns);
  printf("BENCH cov_share med=%.1fus p95=%.1fus max=%.1fus new=%lu reused=%lu srv_conns=%lu\n",
         covShared.medUs, covShared.p95Us, covShared.maxUs,
         (unsigned long)covShared.newConns, (unsigned long)covShared.reusedConns, (unsigned long)sharedSrvConns);
  printf("BENCH large_256k med=%.1fus p95=%.1fus max=%.1fus bytes=%lu\n",
         large.medUs, large.p95Us, large.maxUs, (unsigned long)large.bytes);
  {
    struct rusage ru{};
    getrusage(RUSAGE_SELF, &ru);
    auto m = manga_net::Read();
    printf("BENCH metrics req=%lu bytes=%lu new=%lu reused=%lu fail=%lu maxrss_kb=%ld\n",
           (unsigned long)m.requests, (unsigned long)m.bytes,
           (unsigned long)m.newConns, (unsigned long)m.reusedConns,
           (unsigned long)m.failures, (long)ru.ru_maxrss);
  }
  printf("PASS r08f2b host bench + adversarial tests\n");

  srv.shutdown();
  curl_global_cleanup();
  return 0;
}
