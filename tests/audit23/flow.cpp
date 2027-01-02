// Manga3DS AUDIT23 host real-behavior suite.
// Exercises the real Session/Prediction17/Adjacent15/Network/manga_online
// code against a local HTTPS fixture server. Host 3ds.h stubs provide input,
// clocks and threads; this is not an ARM/console runtime measurement.
#include "../../source/manga.cpp"
#include "formats/cbz/cbz_state.h"
#include "formats/common/format_limits.h"
#include "formats/common/image_buffer.h"
#include "shared/online_page_index.h"
#include "shared/online_page_identity.h"

#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include <sys/statvfs.h>
namespace sd_space_query {bool Query(uint64_t *freeBytes,uint64_t *totalBytes){struct statvfs st{};if(statvfs(".",&st))return false;if(freeBytes)*freeBytes=(uint64_t)st.f_bavail*st.f_frsize;if(totalBytes)*totalBytes=(uint64_t)st.f_blocks*st.f_frsize;return true;}}
CbzArchiveReader::CbzArchiveReader() : archive_(nullptr) {}
CbzArchiveReader::~CbzArchiveReader() {}
namespace battery_utils {
bool ReadBatteryState(u8 *, bool *, bool *) { return false; }
}
fixed_layout_gpu::TextureCache::~TextureCache() {}
// Local download/decode paths are covered by the existing CBZ suites; this
// harness only needs link-compatible stubs for sections referenced by
// Session::run's download branch and local cover recovery.
extern "C" zipFile zipOpen(const char *, int) { return nullptr; }
extern "C" int zipOpenNewFileInZip(zipFile, const char *, const zip_fileinfo *,
                                   const void *, uInt, const void *, uInt,
                                   const char *, int, int) { return -1; }
extern "C" int zipWriteInFileInZip(zipFile, const void *, unsigned) { return -1; }
extern "C" int zipCloseFileInZip(zipFile) { return -1; }
extern "C" int zipClose(zipFile, const char *) { return -1; }
bool IndexCbzArchiveEntries(const std::string &, std::vector<CbzPageEntry> *) {
  return false;
}
bool ReadCbzArchiveEntryBytes(const std::string &, const CbzPageEntry &,
                              std::vector<unsigned char> *, size_t) {
  return false;
}
bool DecodeCbzPageImage(const std::vector<unsigned char> &, int, int, int,
                        CbzDecodedPage *, bool) { return false; }
bool ScaleCbzBitmap(const CbzBitmap &, int, int, bool, CbzBitmap *) {
  return false;
}

// The menu APT fixture intentionally never reaches these unrelated App or
// updater routes. Link explicit inert/aborting stubs instead of making any
// external GitHub request or pretending an update has succeeded.
App *App::GetInstance(){return nullptr;}
const reading_stats::Store &App::ReadingStats() const{std::abort();}
void App::ApplyReadingMode(reading_mode_utils::Mode){std::abort();}
void App::MarkBookLayoutDirty(){std::abort();}
namespace manga_updater {
Result CurlTransport::Get(const std::string&,Request,uint64_t,const Sink&,const Progress&){std::abort();}
Result Check(Transport&,const std::string&,Release&,const Progress&){std::abort();}
Result Stage(Transport&,const Release&,const std::string&,Kind,const std::string&,std::string&,const Progress&){std::abort();}
}
using namespace m3;

namespace {

std::string gBase, gJpegPath, gStatsPath;

std::string envOrDie(const char *name) {
  const char *v = std::getenv(name);
  if (!v || !*v) {
    std::fprintf(stderr, "missing env %s\n", name);
    std::exit(2);
  }
  return v;
}

std::string readFile(const std::string &path) {
  std::ifstream in(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
}

// A JPEG padded with actual COM marker segments (not junk after EOI).
// This keeps the production complete-image validation active while exercising
// exact cache byte/capacity boundaries using synthetic image data.
std::string largeCompleteJpeg(const std::string& jpeg,size_t target) {
 if(jpeg.size()>=target||jpeg.size()<4||target-jpeg.size()<4) return jpeg;
 std::string out;out.reserve(target);out.append(jpeg,0,2);
 size_t left=target-jpeg.size();
 while(left){size_t n=std::min<size_t>(left,65537);if(left>n&&left-n<4)n-=4-(left-n);
  out.push_back(char(0xff));out.push_back(char(0xfe));const unsigned length=unsigned(n-2);
  out.push_back(char(length>>8));out.push_back(char(length&255));out.append(n-4,'c');left-=n;
 }
 out.append(jpeg,2,std::string::npos);return out;
}

std::string logText(const char *name) {
  audit19::flushAll();
  return readFile(std::string("sdmc:/3ds/manga3ds/") + name);
}

int countLines(const std::string &text, const std::string &needle) {
  int count = 0;
  size_t pos = 0;
  while ((pos = text.find(needle, pos)) != std::string::npos) {
    ++count;
    pos += needle.size();
  }
  return count;
}

int statCount(const std::string &path) {
  std::ifstream in(gStatsPath);
  std::string line;
  int count = 0;
  while (std::getline(in, line))
    if (line == path) ++count;
  return count;
}

void check(bool ok, const char *what) {
  if (!ok) {
    std::fprintf(stderr, "AUDIT23 CHECK FAILED: %s\n", what);
    std::exit(1);
  }
}

template <class F> bool waitUntil(F f, int timeoutMs = 5000) {
  using namespace std::chrono;
  const auto deadline = steady_clock::now() + milliseconds(timeoutMs);
  while (!f()) {
    if (steady_clock::now() >= deadline) return false;
    std::this_thread::sleep_for(milliseconds(2));
  }
  return true;
}

void resetRuntime() {
  m3::stop = false;
  m3::cancel = false;
  m3::display_calls = 0;
  m3::session = Session();
  m3::passage15() = Passage15();
  m3::shown12() = Progress12();
  m3::requested12() = Progress12();
  m3::autoTarget15.clear();
  m3::legacyParent15.clear();
  m3::adjacent15.clear();
  m3::prediction17.reset();
  hostResetInput();
  hostExtraMs.store(0);
}

std::string seriesUrl(const char *slug) {
  return gBase + "/manga/1/" + slug;
}
std::string chapterUrl(const char *name) {
  return gBase + "/chapter/" + name;
}
std::string imageUrl(const char *name, int page1) {
  return gBase + "/img/" + name + "/p" + std::to_string(page1) + ".jpg";
}
std::string folderUrl(const std::string &s) { return s; }

std::string saveProgress(const std::string &parent,
                         const std::string &chapter, int page, int count) {
  const std::string online = "Online - " + filename(parent, chapter);
  check(save("page" + idof(online),
             {online, std::to_string(page), std::to_string(count)}),
        "save progress");
  return online;
}

void configureDirect(const std::string &parent, const List &chapters, int pos,
                     bool single = true) {
  session.parent = parent;
  session.chapters = chapters;
  session.pos = pos;
  session.single = single;
  session.direct = true;
}

std::string openSessionDirect(const char *origin) {
  audit19::begin(origin);
  Network net;
  std::string target = session.run(net);
  audit19::flushAll();
  return target;
}

bool readAndDraw(const std::string &target, int page) {
  std::vector<CbzPageEntry> entries;
  if (!manga_online::Index(target, &entries) || page < 0 ||
      page >= (int)entries.size())
    return false;
  audit19::drawRequest(page);
  std::vector<unsigned char> bytes;
  const bool ok = manga_online::Read(entries[page], &bytes,
                                     format_limits::kMaxCbzPageEntryBytes);
  if (ok && !bytes.empty()) {
    audit19::finish(page);
    return true;
  }
  audit19::cancel("draw_failed");
  return false;
}

struct FakeBook {
  std::string name;
  int page = 0;
  int count = 0;
  const char *GetFileName() { return name.c_str(); }
  int GetPageCount() { return count; }
  void SetPosition(int p) { page = p; }
};

void testSavedPageAndReusedIndex() {
  const std::string parent = seriesUrl("series-one");
  const std::string chap = chapterUrl("one");
  const std::string online = saveProgress(parent, chap, 2, 4);
  resetRuntime();
  configureDirect(parent, {chap}, 0);
  std::string target = openSessionDirect("history");
  check(target == "manga-online:/" + online, "virtual target name");
  check(statCount("/chapter/one") == 1, "one chapter index request");
  check(statCount("/img/one/p3.jpg") == 0, "image not fetched before read");
  std::vector<CbzPageEntry> entries;
  check(manga_online::Index(target, &entries) && entries.size() == 4,
        "index from session");
  check(entries[2].path == imageUrl("one", 3), "saved page maps to third url");
  FakeBook book;
  book.name = online;
  book.count = 4;
  requested12() = readProgress(online);
  check(requested12().page == 2 && requested12().count == 4,
        "requested page restored");
  Progress12 req = requested12();
  req.restore(&book);
  check(book.page == 2, "reader restores saved page 2");
  check(readAndDraw(target, 2), "read saved page");
  check(statCount("/img/one/p3.jpg") == 1, "image downloaded once");
  std::string openLog = logText("r07.log");
  std::string httpLog = logText("r07_http.log");
  std::string memoryLog = logText("r07_memory.log");
  check(openLog.find("stage=requested_page page=2") != std::string::npos,
        "requested_page log");
  check(openLog.find("stage=saved_page page=2") != std::string::npos,
        "saved_page log");
  check(openLog.find("stage=draw page=2") != std::string::npos &&
            openLog.find("first_page_ms=") != std::string::npos,
        "first page draw log");
  check(httpLog.find("cache19") != std::string::npos &&
            httpLog.find("result=miss") != std::string::npos &&
            httpLog.find("transfer19") != std::string::npos &&
            httpLog.find("dns_ms=") != std::string::npos &&
            httpLog.find("connect_ms=") != std::string::npos &&
            httpLog.find("tls_ms=") != std::string::npos &&
            httpLog.find("first_ms=") != std::string::npos &&
            httpLog.find("total_ms=") != std::string::npos,
        "http transfer telemetry");
  check(memoryLog.find("stage=open_begin") != std::string::npos &&
            memoryLog.find("stage=first_page") != std::string::npos,
        "memory telemetry");

  // Reopen the same chapter: Session must reuse its RAM index and the image
  // cache must satisfy the read without another HTTP request.
  session.direct = true;
  session.single = true;
  session.pos = 0;
  const std::string target2 = openSessionDirect("menu");
  check(target2 == target, "same virtual target");
  check(statCount("/chapter/one") == 1, "reused index did not refetch");
  check(readAndDraw(target2, 2), "cached page read");
  check(statCount("/img/one/p3.jpg") == 1, "cached image not refetched");
  openLog = logText("r07.log");
  httpLog = logText("r07_http.log");
  check(openLog.find("source=session") != std::string::npos,
        "index_ram session log");
  check(httpLog.find("result=hit") != std::string::npos,
        "cache hit log");
  check(httpLog.find("source=network") != std::string::npos,
        "network source log");
}

void testPredictionFinishedReused() {
  const std::string parent = seriesUrl("pred-series");
  const std::string chap = chapterUrl("pred-one");
  const std::string online = saveProgress(parent, chap, 2, 4);
  resetRuntime();
  prediction17.select(chap);
  hostAdvance(400);
  gridPredict18(parent, chap, false);
  check(prediction17.job.handle != nullptr &&
            prediction17.job.active == chap &&
            prediction17.job.prepared.empty(),
        "grid prediction started index");
  check(waitUntil([&] {
          prediction17.pump(true);
          return prediction17.valid(chap) &&
                 prediction17.job.images16.count(
                     prediction17.job.imageUrl) != 0;
        }),
        "prediction finished index and image");
  check(statCount("/chapter/pred-one") == 1, "prediction index once");
  check(statCount("/img/pred-one/p3.jpg") == 1,
        "prediction image only target page");
  configureDirect(parent, {chap}, 0);
  std::string target = openSessionDirect("grid");
  check(target == "manga-online:/" + online, "virtual target from prediction");
  check(statCount("/chapter/pred-one") == 1,
        "prediction index reused without HTTP");
  check(readAndDraw(target, 2), "read computed page from prediction");
  check(statCount("/img/pred-one/p3.jpg") == 1,
        "cache hit from prediction, no duplicate download");
  check(statCount("/img/pred-one/p1.jpg") == 0, "no duplicate page fetch");
  const std::string openLog = logText("r07.log");
  const std::string httpLog = logText("r07_http.log");
  check(openLog.find("source=prediction") != std::string::npos,
        "index_ram prediction log");
  check(openLog.find("stage=index_ready") != std::string::npos &&
            openLog.find("stage=image_ready") != std::string::npos,
        "prediction ready telemetry");
  check(openLog.find("stage=prediction_cached") != std::string::npos &&
            openLog.find("stage=prediction_cached") != std::string::npos &&
            openLog.find("stage=prediction_cached") != std::string::npos,
        "prediction_cached log");
  {
    const size_t at = openLog.find("stage=prediction_cached");
    const size_t lineEnd = openLog.find('\n', at);
    const std::string line = openLog.substr(at, lineEnd - at);
    const size_t bytesAt = line.find("bytes=");
    check(bytesAt != std::string::npos &&
              std::atoi(line.c_str() + bytesAt + 6) > 0,
          "prediction_cached reports real bytes");
  }
  check(httpLog.find("result=hit") != std::string::npos,
        "reader hit cached predicted page");
  check(httpLog.find("duplicate=1") == std::string::npos,
        "no duplicate download flagged");
}

void testPredictionInflightAdopted(bool encoded=false) {
  const std::string parent = seriesUrl("adopt-series");
  const std::string chap = chapterUrl("adopt-slow-one");
  saveProgress(parent, chap, 1, 4);
  resetRuntime();
  prediction17.select(chap);
  hostAdvance(400);
  gridPredict18(parent, chap, false);
  check(waitUntil([&] {
          prediction17.pump(true);
          return prediction17.valid(chap) &&
                 prediction17.job.handle != nullptr &&
                 prediction17.job.active == prediction17.job.imageUrl &&
                 prediction17.job.images16.empty();
        }),
        "prediction image in flight");
  // Kick the multi handle once so the request reaches the slow server while
  // it must remain in flight for adoption by the session open.
  prediction17.pump(true);
  check(waitUntil([&] { return statCount("/img/adopt-slow-one/p2.jpg") == 1; },
                  1000),
        "image request reached server");
  check(prediction17.job.handle != nullptr &&
            prediction17.job.images16.empty(),
        "slow image still in flight");
  configureDirect(parent, {chap}, 0);
  audit19::begin("grid");
  Network net;
  using namespace std::chrono;
  const auto started = steady_clock::now();
  std::string target = session.run(net);
  const long long openMs =
      duration_cast<milliseconds>(steady_clock::now() - started).count();
  check(!target.empty(), "open returned while image in flight");
  check(openMs < 350, "open did not wait for slow image");
  check(statCount("/img/adopt-slow-one/p2.jpg") == 1,
        "no second image request for adopted transfer");
  std::vector<CbzPageEntry> entries;
  check(manga_online::Index(target, &entries) && entries.size() == 4,
        "index after adoption");
  audit19::drawRequest(1);
  if(encoded){
    manga_online::EncodedBytes first,second,fail;
    check(manga_online::ReadEncoded(entries[1],&first,format_limits::kMaxCbzPageEntryBytes)
       &&first.text&&!first.vec, "adopted transfer returns immutable string");
    const auto jpeg=readFile(gJpegPath);
    check(first.size()==jpeg.size()&&memcmp(first.data(),jpeg.data(),jpeg.size())==0,
       "adopted bytes exact");
    auto& available=network_buffer_guard::TestAvailableBytes();available.store(network_buffer_guard::kSpareHeapBytes);
    check(manga_online::ReadEncoded(entries[1],&second,first.size())&&first.text==second.text,
       "cache reuses adopted allocation under pressure");
    check(!manga_online::ReadEncoded(entries[1],&fail,first.size()-1)&&!fail,
       "adopted cache respects output limit");
    std::atomic<bool> cancel{true};
    check(!manga_online::ReadEncoded(entries[1],&fail,first.size(),&cancel)&&!fail,
       "adopted cache respects cancellation");
    available.store(UINT64_MAX);
    manga_online::Prepare("Online - next.cbz",chapterUrl("next-after-adopt"),{imageUrl("next-after-adopt",1)});
    check(first.size()==jpeg.size()&&memcmp(first.data(),jpeg.data(),jpeg.size())==0,
       "adopted allocation survives generation change");
  }else{
    std::vector<unsigned char> bytes;
    check(manga_online::Read(entries[1], &bytes,
                             format_limits::kMaxCbzPageEntryBytes) &&
              bytes.size() > 2 && bytes[0] == 0xff && bytes[1] == 0xd8,
          "reader completed adopted transfer");
  }
  audit19::finish(1);
  check(statCount("/img/adopt-slow-one/p2.jpg") == 1,
        "adopted transfer was reused, not duplicated");
  const std::string openLog = logText("r07.log");
  const std::string httpLog = logText("r07_http.log");
  check(openLog.find("stage=image_adopted") != std::string::npos,
        "image adopted logged");
  check(httpLog.find("transfer_reuse") != std::string::npos &&
            httpLog.find("source=prediction_reuse") != std::string::npos,
        "transfer reuse logged");
  check(httpLog.find("transfer19") != std::string::npos &&
            httpLog.find("status=200") != std::string::npos,
        "adopted transfer completed log");
  check(httpLog.find("duplicate=1") == std::string::npos,
        "adoption not a duplicate download");
}

void testIndexInflightSlow() {
  const std::string parent = seriesUrl("slowindex-series");
  const std::string chap = chapterUrl("slowindex-one");
  const std::string online = saveProgress(parent, chap, 2, 4);
  resetRuntime();
  prediction17.select(chap);
  hostAdvance(400);
  gridPredict18(parent, chap, false);
  check(prediction17.job.handle != nullptr &&
            prediction17.job.prepared.empty() &&
            prediction17.job.active == chap,
        "slow index in flight");
  configureDirect(parent, {chap}, 0);
  const std::string target = openSessionDirect("history");
  check(target == "manga-online:/" + online, "slow prediction index opened");
  check(statCount("/chapter/slowindex-one") == 1,
        "in-flight index reused without duplicate HTTP");
  check(readAndDraw(target, 2), "read page after slow index");
  check(statCount("/img/slowindex-one/p3.jpg") == 1,
        "image fetched once after slow index");
  const std::string openLog = logText("r07.log");
  check(openLog.find("stage=index_wait") != std::string::npos,
        "index wait logged");
  check(openLog.find("source=prediction") != std::string::npos,
        "prediction index reused after wait");
}

void testCancelDuringIndexWait() {
  const std::string parent = seriesUrl("cancel-series");
  const std::string chap = chapterUrl("slowindex-cancel-one");
  saveProgress(parent, chap, 1, 4);
  resetRuntime();
  prediction17.select(chap);
  hostAdvance(400);
  gridPredict18(parent, chap, false);
  check(waitUntil([&] {
          prediction17.pump(true);
          return statCount("/chapter/slowindex-cancel-one") == 1;
        }),
        "slow index request reached server");
  check(prediction17.job.handle != nullptr &&
            prediction17.job.prepared.empty(),
        "index in flight before cancel");
  configureDirect(parent, {chap}, 0);
  audit19::begin("history");
  hostPushKey(KEY_B);
  Network net;
  const std::string target = session.run(net);
  audit19::flushAll();
  check(target.empty(), "B cancels pending open");
  check(statCount("/chapter/slowindex-cancel-one") == 1,
        "no fallback HTTP request after cancel");
  const std::string openLog = logText("r07.log");
  check(openLog.find("stage=index_wait") != std::string::npos,
        "wait logged before cancel");
  check(openLog.find("reason=user_cancel") != std::string::npos,
        "user cancellation reason logged");
  check(prediction17.job.handle == nullptr, "prediction cancelled");
}

void testLateResponseTimeoutFallback() {
  const std::string parent = seriesUrl("late-series");
  const std::string chap = chapterUrl("late-one");
  const std::string online = saveProgress(parent, chap, 1, 4);
  resetRuntime();
  prediction17.select(chap);
  hostAdvance(400);
  gridPredict18(parent, chap, false);
  check(prediction17.job.handle != nullptr &&
            prediction17.job.active == chap,
        "late index in flight");
  configureDirect(parent, {chap}, 0);
  const std::string target = openSessionDirect("grid");
  check(target == "manga-online:/" + online, "fallback opened fresh index");
  check(statCount("/chapter/late-one") == 2,
        "timed out prediction plus fallback HTTP");
  check(readAndDraw(target, 1), "read after late response fallback");
  check(statCount("/img/late-one/p2.jpg") == 1,
        "image fetched once after fallback");
  const std::string openLog = logText("r07.log");
  check(openLog.find("stage=index_timeout") != std::string::npos,
        "index timeout logged");
  check(openLog.find("stage=index_http") != std::string::npos,
        "fallback index HTTP logged");
  // Let the server finish its deliberately late first response so it cannot
  // disturb later scenarios; the stale curl handle is already detached.
  std::this_thread::sleep_for(std::chrono::milliseconds(900));
  check(statCount("/chapter/late-one") == 2, "late reply caused no extra request");
  check(statCount("/img/late-one/p2.jpg") == 1, "late reply did not refetch image");
}

void repeat06(){
 resetRuntime();
 Network menu;
 for(int i=0;i<10;++i){
  Network isolated;isolated.isolated=true;
  for(Network *n:{&menu,&isolated}){
   string data;
   check(n->get(chapterUrl("probe-repeat"),data),"repeated HTTPS");
   check(result23(*n)==0 && status23(*n)==200,"status by reference");
   check(n->get(chapterUrl("probe-repeat"),data),"handle survives result lookup");
   n->lastResult=CURLE_OPERATION_TIMEDOUT;
   check(result23(*n)==28 && status23(*n)==200,"timeout code preserved");
  }
 }
}
void testNetworkErrorsAndMalformed() {
  resetRuntime();
  const std::string parent = seriesUrl("error-series");
  const std::string errChap = chapterUrl("error-one");
  saveProgress(parent, errChap, 0, 4);
  configureDirect(parent, {errChap}, 0);
  std::string target = openSessionDirect("history");
  check(!target.empty(), "index fetched for 404 image chapter");
  std::vector<CbzPageEntry> entries;
  check(manga_online::Index(target, &entries) && entries.size() == 4,
        "index available");
  std::vector<unsigned char> bytes;
  check(!manga_online::Read(entries[0], &bytes,
                            format_limits::kMaxCbzPageEntryBytes) &&
            bytes.empty(),
        "404 image rejected");
  check(!manga_online::Read(entries[0], &bytes,
                            format_limits::kMaxCbzPageEntryBytes),
        "404 image retry fails without cache pollution");
  check(statCount("/img/error-one/p1.jpg") == 2,
        "failed image retried over network");
  std::string httpLog = logText("r07_http.log");
  check(httpLog.find("reason=http") != std::string::npos &&
            httpLog.find("status=404") != std::string::npos,
        "HTTP error telemetry");
  check(httpLog.find("duplicate=1") == std::string::npos,
        "failed retry not flagged duplicate");
  audit19::finish(0);

  // Malformed image payload with HTTP 200.
  resetRuntime();
  const std::string badChap = chapterUrl("bad-one");
  saveProgress(parent, badChap, 0, 4);
  configureDirect(parent, {badChap}, 0);
  target = openSessionDirect("history");
  check(target == "manga-online:/Online - " + filename(parent, badChap),
        "bad chapter virtual target");
  check(manga_online::Index(target, &entries) && entries.size() == 4,
        "bad chapter index");
  check(!manga_online::Read(entries[0], &bytes,
                            format_limits::kMaxCbzPageEntryBytes) &&
            bytes.empty(),
        "malformed image rejected");
  httpLog = logText("r07_http.log");
  check(httpLog.find("reason=format") != std::string::npos,
        "format failure telemetry");

  // Unreachable image endpoint.
  const std::string dead = "https://127.0.0.1:1/img/dead/p1.jpg";
  manga_online::Prepare("Online - dead.cbz", chapterUrl("dead-chapter"),
                        {dead});
  CbzPageEntry e;
  e.path = dead;
  e.normalized_path = chapterUrl("dead-chapter");
  check(!manga_online::Read(e, &bytes, format_limits::kMaxCbzPageEntryBytes) &&
            bytes.empty(),
        "connection refused fails cleanly");
  httpLog = logText("r07_http.log");
  check(httpLog.find("reason=transfer") != std::string::npos &&
            httpLog.find("curl=7") != std::string::npos,
        "network transfer error telemetry");

  // Unreachable index via Session: an unavailable console cancels the
  // progress callback, so the failure returns without entering the modal
  // notice loop (which needs a physical dismiss key).
  resetRuntime();
  const std::string deadChap = "https://127.0.0.1:1/chapter/dead";
  configureDirect(parent, {deadChap}, 0);
  audit19::begin("menu");
  hostApt = false;
  Network net;
  const std::string failed = session.run(net);
  audit19::flushAll();
  hostApt = true;
  check(failed.empty(), "unreachable chapter open fails gracefully");
}

void testSlowInterruptedCancelled() {
  resetRuntime();
  const std::string trickleChap = chapterUrl("trickle-one");
  const std::string trickleUrl = imageUrl("trickle-one", 1);
  manga_online::Prepare("Online - trickle.cbz", trickleChap, {trickleUrl});
  CbzPageEntry e;
  e.path = trickleUrl;
  e.normalized_path = trickleChap;
  using namespace std::chrono;
  auto start = steady_clock::now();
  std::vector<unsigned char> bytes;
  check(manga_online::Read(e, &bytes, format_limits::kMaxCbzPageEntryBytes) &&
            bytes.size() > 2,
        "slow trickled transfer succeeds");
  const long long elapsed =
      duration_cast<milliseconds>(steady_clock::now() - start).count();
  check(elapsed >= 250, "trickled transfer actually waited for chunks");
  std::string httpLog = logText("r07_http.log");
  check(httpLog.find("transfer19") != std::string::npos &&
            httpLog.find("source=network") != std::string::npos &&
            httpLog.find("status=200") != std::string::npos &&
            httpLog.find("bytes=") != std::string::npos,
        "slow transfer telemetry");
  check(httpLog.find("cache19") != std::string::npos &&
            httpLog.find("result=store") != std::string::npos,
        "slow transfer stored");

  // Interrupted body: partial JPEG then server closes.
  const std::string intrChap = chapterUrl("interrupt-one");
  const std::string intrUrl = imageUrl("interrupt-one", 1);
  manga_online::Prepare("Online - intr.cbz", intrChap, {intrUrl});
  e.path = intrUrl;
  e.normalized_path = intrChap;
  bytes.clear();
  check(!manga_online::Read(e, &bytes, format_limits::kMaxCbzPageEntryBytes) &&
            bytes.empty(),
        "interrupted transfer rejected");
  check(!manga_online::Read(e, &bytes, format_limits::kMaxCbzPageEntryBytes),
        "interrupted transfer not cached");
  check(statCount("/img/interrupt-one/p1.jpg") == 2,
        "interrupted transfer retried over network");
  httpLog = logText("r07_http.log");
  check(httpLog.find("reason=transfer") != std::string::npos,
        "interrupted transfer failure telemetry");

  // Cancel a slow transfer from another thread through the cancel flag.
  const std::string cancelChap = chapterUrl("cancel-transfer-one");
  const std::string cancelUrl = imageUrl("trickle-cancel", 1);
  manga_online::Prepare("Online - cancel.cbz", cancelChap, {cancelUrl});
  std::atomic<bool> cancelFlag{false};
  bool cancelledOk = true;
  std::string cancelledLog;
  std::thread worker([&] {
    CbzPageEntry ce;
    ce.path = cancelUrl;
    ce.normalized_path = cancelChap;
    std::vector<unsigned char> cb;
    manga_online::Connection conn;
    cancelledOk = manga_online::Read(ce, &cb,
                                     format_limits::kMaxCbzPageEntryBytes,
                                     &cancelFlag, &conn);
    check(cb.empty(), "cancelled transfer has no bytes");
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(60));
  cancelFlag.store(true, std::memory_order_release);
  worker.join();
  check(!cancelledOk, "cancelled transfer returns false");
  httpLog = logText("r07_http.log");
  check(httpLog.find("reason=cancel") != std::string::npos &&
            httpLog.find("curl=42") != std::string::npos,
        "transfer cancellation telemetry with CURL abort code");
  check(statCount("/img/trickle-cancel/p1.jpg") == 1,
        "cancelled transfer not repeated");
}

static std::chrono::steady_clock::time_point mainCancelDeadline;
static int mainCancelPolls=0;
static bool testMainCancelPoll(){++mainCancelPolls;return std::chrono::steady_clock::now()>=mainCancelDeadline;}
void testMainReaderCancel(){
 resetRuntime();const auto chap=chapterUrl("main-cancel-recover"),url=imageUrl("trickle-main-cancel",1);manga_online::Prepare("Online - main cancel.cbz",chap,{url});CbzPageEntry e;e.path=url;e.normalized_path=chap;
 manga_online::Connection conn;conn.singleIdle=true;conn.mainCancel=testMainCancelPoll;mainCancelPolls=0;mainCancelDeadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(60);manga_online::SharedBytes bytes;
 check(!manga_online::ReadShared(e,&bytes,format_limits::kMaxCbzPageEntryBytes,nullptr,&conn)&&!bytes&&conn.wasCancelled,"foreground cancel aborts without bytes");
 check(mainCancelPolls>0&&!manga_online::CachedPage(e),"foreground cancelled page not cached");check(statCount("/img/trickle-main-cancel/p1.jpg")<=1,"no automatic retry");
 conn.mainCancel=nullptr;check(manga_online::ReadShared(e,&bytes,format_limits::kMaxCbzPageEntryBytes,nullptr,&conn)&&bytes,"explicit retry succeeds");
 conn.mainCancel=testMainCancelPoll;mainCancelPolls=0;mainCancelDeadline=std::chrono::steady_clock::now();bytes.reset();check(manga_online::ReadShared(e,&bytes,format_limits::kMaxCbzPageEntryBytes,nullptr,&conn)&&bytes&&mainCancelPolls==0,"hot hit not polled");
}

void testLowHeapReceive(){
 resetRuntime();
 const auto chap=chapterUrl("heap-recovery"),url=imageUrl("heap-recovery",1);
 manga_online::SetLowMemory(true);
 manga_online::Prepare("Online - heap.cbz",chap,{url});
 CbzPageEntry e;e.path=url;e.normalized_path=chap;
 manga_online::Connection conn;manga_online::SharedBytes bytes;
 auto& available=network_buffer_guard::TestAvailableBytes();
 available.store(network_buffer_guard::kSpareHeapBytes);
 check(!manga_online::ReadShared(e,&bytes,format_limits::kMaxCbzPageEntryBytes,nullptr,&conn)&&!bytes,
       "low heap aborts real TLS transfer before allocation");
 check(!manga_online::CachedPage(e),"rejected transfer not cached");
 std::string body;
 char sample[4096]={};
 check(m3::receive(sample,1,sizeof(sample),&body)==0&&body.empty(),"generic receive rejects growth");
 check(m3::usReceive(sample,1,sizeof(sample),&body)==0&&body.empty(),"search refuses allocation");
 check(m3::receiveCover(sample,1,sizeof(sample),&body)==0&&body.empty(),"cover refuses allocation");
 available.store(UINT64_MAX);
 check(manga_online::ReadShared(e,&bytes,format_limits::kMaxCbzPageEntryBytes,nullptr,&conn)&&bytes&&!bytes->empty(),
       "same page succeeds after heap recovers");
 check(m3::receive(sample,1,sizeof(sample),&body)==sizeof(sample),"metadata receive recovers");
 const auto nextChap=chapterUrl("heap-cached-copy"),nextUrl=imageUrl("heap-cached-copy",1);
 manga_online::Prepare("Online - cached heap.cbz",nextChap,{nextUrl});
 const auto jpeg=readFile(gJpegPath);
 check(manga_online::Prime15(nextChap,nextUrl,jpeg),"predictive string cached before pressure");
 e.path=nextUrl;e.normalized_path=nextChap;bytes.reset();
 available.store(network_buffer_guard::kSpareHeapBytes);
 check(!manga_online::ReadShared(e,&bytes,format_limits::kMaxCbzPageEntryBytes,nullptr,&conn)&&!bytes,
       "cached string copy blocked under pressure");
 check(manga_online::CachedPage(e),"cached original kept");
 available.store(UINT64_MAX);
 check(manga_online::ReadShared(e,&bytes,format_limits::kMaxCbzPageEntryBytes,nullptr,&conn)&&bytes,
       "cached string converts on explicit retry");
 std::vector<unsigned char> copied;
 available.store(network_buffer_guard::kSpareHeapBytes);
 check(!manga_online::Read(e,&copied,format_limits::kMaxCbzPageEntryBytes)&&copied.empty(),
       "compatibility copy blocked under pressure");
 available.store(UINT64_MAX);
 check(manga_online::Read(e,&copied,format_limits::kMaxCbzPageEntryBytes)&&copied.size()==jpeg.size(),
       "copy recovers and original remains cached");
}
void testEncodedCacheView(){
 resetRuntime();const auto chap=chapterUrl("encoded-view"),url=imageUrl("encoded-view",1);
 manga_online::SetLowMemory(true);manga_online::Prepare("Online - view.cbz",chap,{url});
 const auto jpeg=readFile(gJpegPath),large=largeCompleteJpeg(jpeg,1536u*1024u);
 check(manga_online::Prime15(chap,url,large),"large predictive string cached");
 CbzPageEntry e;e.path=url;e.normalized_path=chap;
 manga_online::EncodedBytes first,second,fail;
 auto& available=network_buffer_guard::TestAvailableBytes();available.store(network_buffer_guard::kSpareHeapBytes);
 check(manga_online::ReadEncoded(e,&first,large.size())&&first.text&&!first.vec&&first.size()==large.size(),"borrow predictive string even when copy is disallowed");
 check(manga_online::ReadEncoded(e,&second,large.size())&&second.data()==first.data()&&second.text==first.text,"one shared immutable allocation");
 check(memcmp(first.data(),large.data(),large.size())==0,"borrowed image bytes exact");
 check(!manga_online::ReadEncoded(e,&fail,large.size()-1)&&!fail,"borrow does not bypass page limit");
 std::atomic<bool> cancel{true};check(!manga_online::ReadEncoded(e,&fail,large.size(),&cancel)&&!fail,"borrow respects cancellation");
 manga_online::SharedBytes legacy;check(!manga_online::ReadShared(e,&legacy,large.size())&&!legacy,"legacy copy still respects heap guard");
 available.store(UINT64_MAX);
 const auto next=chapterUrl("encoded-next");List urls={imageUrl("encoded-next",1),imageUrl("encoded-next",2)};
 manga_online::Prepare("Online - view next.cbz",next,urls);
 check(memcmp(first.data(),large.data(),large.size())==0,"old borrower alive across prepare");
 check(manga_online::Prime15(next,urls[0],large)&&!manga_online::Prime15(next,urls[1],large),"retired string still charged to Old cache");
 first.reset();second.reset();check(manga_online::Prime15(next,urls[1],large),"cache charge released with last borrower");
 const auto real=chapterUrl("encoded-network"),realUrl=imageUrl("encoded-network",1);
 manga_online::Prepare("Online - view network.cbz",real,{realUrl});e.path=realUrl;e.normalized_path=real;
 check(manga_online::ReadEncoded(e,&first,format_limits::kMaxCbzPageEntryBytes)&&first.vec&&!first.text&&first.size()==jpeg.size(),"ordinary HTTPS receive returns shared vector");
 check(memcmp(first.data(),jpeg.data(),jpeg.size())==0&&statCount("/img/encoded-network/p1.jpg")==1,"actual network bytes exact; one transfer");
}
void testOldCacheLimit(){
 resetRuntime();const auto chap=chapterUrl("old-cache-limit");List urls;for(int i=1;i<=12;++i)urls.push_back(imageUrl("old-cache-limit",i));manga_online::Prepare("Online - old-cache.cbz",chap,urls);manga_online::SetLowMemory(true);const string jpeg=readFile(gJpegPath);int accepted=0;for(auto&u:urls)accepted+=manga_online::Prime15(chap,u,jpeg)?1:0;check(accepted>0&&accepted<=6,"Old device cache capped at six pages");int stored=0;for(auto&u:urls){CbzPageEntry e;e.path=u;e.normalized_path=chap;stored+=manga_online::CachedPage(e)?1:0;}check(stored==accepted&&stored<=6,"Old cache membership bounded");
 const auto largeChap=chapterUrl("old-cache-bytes");List largeUrls={imageUrl("old-cache-bytes",1),imageUrl("old-cache-bytes",2),imageUrl("old-cache-bytes",3)};
 manga_online::Prepare("Online - old bytes.cbz",largeChap,largeUrls);const auto large=largeCompleteJpeg(jpeg,1536u*1024u);
 check(large.size()==1536u*1024u&&m3::imageCompleteBytes((const unsigned char*)large.data(),large.size()),"Old cache large fixture complete");
 for(size_t i=0;i<largeUrls.size();i++)check(manga_online::Prime15(largeChap,largeUrls[i],large)==(i<2),"Old 4MiB cache byte cap");
 manga_online::SetLowMemory(false);
}
void testRapidPagesAndSelection() {
  resetRuntime();
  const std::string parent = seriesUrl("rapid-series");
  const std::string chap = chapterUrl("rapid-one");
  List urls;
  for (int i = 1; i <= 4; ++i) urls.push_back(imageUrl("rapid-one", i));
  manga_online::Prepare("Online - rapid.cbz", chap, urls);
  const int order[] = {3, 1, 2, 0, 2, 1, 3, 0};
  for (int index : order) {
    CbzPageEntry e;
    e.path = urls[index];
    e.normalized_path = chap;
    std::vector<unsigned char> bytes;
    check(manga_online::Read(e, &bytes,
                             format_limits::kMaxCbzPageEntryBytes) &&
              !bytes.empty(),
          "rapid page read");
  }
  for (int i = 1; i <= 4; ++i)
    check(statCount("/img/rapid-one/p" + std::to_string(i) + ".jpg") == 1,
          "each rapid page downloaded once");
  std::string httpLog = logText("r07_http.log");
  check(countLines(httpLog, "result=hit") >= 4, "rapid repeats hit cache");
  check(httpLog.find("duplicate=1") == std::string::npos,
        "rapid page changes caused no duplicate downloads");

  // Cached page larger than caller limit is rejected without eviction.
  CbzPageEntry small;
  small.path = urls[0];
  small.normalized_path = chap;
  std::vector<unsigned char> bytes;
  check(!manga_online::Read(small, &bytes, 1), "cache limit rejection");
  httpLog = logText("r07_http.log");
  check(httpLog.find("result=hit_rejected") != std::string::npos,
        "cache hit rejected telemetry");
  check(manga_online::Read(small, &bytes,
                           format_limits::kMaxCbzPageEntryBytes) &&
            !bytes.empty(),
        "cache entry survives rejected smaller limit");

  // Rapid prediction selection: cancel slow A, switch to B, then feed a late A
  // response to ensure it cannot contaminate B.
  resetRuntime();
  const std::string chapA = chapterUrl("slowindex-rapid-a");
  const std::string chapB = chapterUrl("rapid-b");
  prediction17.select(chapA);
  hostAdvance(400);
  gridPredict18(parent, chapA, false);
  check(prediction17.job.handle != nullptr &&
            prediction17.job.active == chapA,
        "prediction A in flight");
  prediction17.select(chapB);
  check(prediction17.job.handle == nullptr, "selection change cancelled A");
  hostAdvance(400);
  gridPredict18(parent, chapB, false);
  check(waitUntil([&] {
          prediction17.pump(true);
          return prediction17.valid(chapB);
        }),
        "prediction B ready");
  const std::string htmlA =
      "<img class='js-page' src='" + imageUrl("rapid-a", 1) + "'>";
  prediction17.accept(chapA, htmlA, false);
  check(prediction17.valid(chapB) &&
            prediction17.job.urls.size() == 4 &&
            prediction17.job.urls[0] == imageUrl("rapid-b", 1),
        "late A response did not replace B prediction");
  prediction17.pump(true);
  check(waitUntil([&] {
          return statCount("/img/rapid-b/p1.jpg") == 1;
        }, 1500),
        "prediction B image request count");
}

void testSplashAptExit(){
 resetRuntime();
 nvMotionMode=3;nvMotionModern=false;hostCloseAtVblank=1;
 nvBoot();
 fprintf(stderr,"splash_apt_after_close=%d\n",hostVblankAfterClose);
 check(!hostApt&&hostVblankAfterClose==0,"final splash double buffer must not draw after OS closure");
 resetRuntime();
 const string parent=K+"/manga/aborted-boot.888";
 check(save("saved",{parent}),"prior favorite fixture");remove(path("libraryV2").c_str());
 libraryReady=false;libraryUnified=uid::Library();owners.clear();memo04.clear();
 hostApt=false;
 const bool bootReady=MangaBoot(false);
 check(!bootReady&&stop&&hostVblankAfterClose==0&&!fileExists(path("libraryV2"))&&!libraryReady,"aborted boot performs no migration or rendering");
 hostApt=true;stop=false;
 puts("PASS splash APT closure before initialization and between final buffers");
}

void testOnlineTransitionRollback(){
 resetRuntime();
 const string parent=seriesUrl("rollback-series"),one=chapterUrl("nav-one"),two=chapterUrl("nav-two");
 configureDirect(parent,{one,two},0,false);
 Network net;const string oldTarget=session.run(net);
 check(!oldTarget.empty()&&manga_online::IsVirtual(oldTarget),"old online chapter opened");
 vector<CbzPageEntry> oldIndex;check(manga_online::Index(oldTarget,&oldIndex)&&oldIndex.size()==4,"old page identity");
 const string oldFile=oldTarget.substr(14);
 shown12().file=oldFile;shown12().page=3;shown12().count=4;bind15(oldTarget);
 passage15().request(1,3,4,3);
 check(tick15()==1&&session.pos==1&&!autoTarget15.empty(),"new chapter prepared before presentation");
 const string nextTarget=autoTarget15;
 vector<CbzPageEntry> nextIndex;check(manga_online::Index(nextTarget,&nextIndex)&&nextIndex.size()==4,"incoming chapter identity");
 // Simulate the real UI abort path after parse, allocation or preload failure.
 autoTarget15.clear();MangaTransitionAbort15(oldFile,3,4,true);
 vector<CbzPageEntry> restored;
 const bool restoredOld=manga_online::Index(oldTarget,&restored)&&restored.size()==oldIndex.size();
 fprintf(stderr,"online_abort_old_index_restored=%d\n",(int)restoredOld);
 check(restoredOld&&session.pos==0&&shown12().file==oldFile&&requested12().page==3,"abort restores outgoing virtual index and session");
 for(size_t i=0;i<restored.size();++i)check(restored[i].path==oldIndex[i].path&&restored[i].normalized_path==oldIndex[i].normalized_path,"exact outgoing page list restored");
 check(!manga_online::Index(nextTarget,&nextIndex),"failed incoming identity invalidated");
 manga_online::SharedBytes bytes;check(manga_online::ReadShared(restored[0],&bytes,format_limits::kMaxCbzPageEntryBytes)&&bytes&&!bytes->empty(),"old chapter can fetch uncached page after abort");
 // Retry the same transition, then commit it. The rollback snapshot must
 // be released and must not revive the previous chapter on a later abort.
 passage15().request(1,3,4,3);
 check(tick15()==1&&session.pos==1,"transition retries after abort");
 check(manga_online::Index(autoTarget15,&nextIndex)&&nextIndex.size()==4,"retry incoming chapter index");
 manga_online::CommitPreparedTransition();
 check(!manga_online::RollbackPreparedTransition()&&!manga_online::Index(oldTarget,&restored),"committed transition cannot roll back to stale identity");
 check(manga_online::Index(autoTarget15,&nextIndex)&&nextIndex.size()==4,"committed new chapter remains valid");
 shown12().file=autoTarget15.substr(14);shown12().page=0;shown12().count=4;
 MangaStop15();
 puts("PASS failed online transition restores prior index and can read old page");
}

void testNeighborAptExit(){
 resetRuntime();
 const string parent=seriesUrl("apt-neighbor-series"),one=chapterUrl("nav-one"),two=chapterUrl("slowindex-apt-neighbor");
 configureDirect(parent,{one,two},0,false);
 session.direct=false;
 auto&shown=shown12();shown.file="Online - "+filename(parent,one);shown.page=3;shown.count=4;
 auto&pass=passage15();pass.enabled=true;pass.edge=1;
 adjacent15.start(two);check(adjacent15.handle!=nullptr,"slow adjacent index in flight");
 hostCloseAtVblank=1;
 const int result=tick15();
 fprintf(stderr,"neighbor_apt_after_close=%d result=%d stop=%d\n",hostVblankAfterClose,result,(int)stop);
 check(!hostApt&&hostVblankAfterClose==0&&result<0&&stop&&session.pos==0&&autoTarget15.empty()&&!adjacent15.handle,
       "OS closure during adjacent wait stops immediately without GSP or transition");
 hostApt=true;adjacent15.clear();stop=false;cancel=false;
 resetRuntime();configureDirect(parent,{one,two},0,false);session.direct=false;
 shown12().file="Online - "+filename(parent,one);shown12().page=3;shown12().count=4;
 passage15().enabled=true;passage15().edge=1;adjacent15.start(two);
 hostApt=false;const int closed=tick15();
 check(closed<0&&stop&&hostVblankAfterClose==0&&session.pos==0&&autoTarget15.empty()&&!adjacent15.handle,
       "closed OS before adjacent wait performs no rendering or navigation");
 hostApt=true;adjacent15.clear();stop=false;cancel=false;
 puts("PASS adjacent transition close before and during predicted wait");
}

void testBidirectionalChaptersAndLocal() {
  resetRuntime();
  const std::string parent = seriesUrl("nav-series");
  const std::string ch1 = chapterUrl("nav-one");
  const std::string ch2 = chapterUrl("nav-two");
  const std::string ch3 = chapterUrl("nav-three");
  List chapters = {ch1, ch2, ch3};
  const std::string online2 = saveProgress(parent, ch2, 3, 4);
  configureDirect(parent, chapters, 1, false);
  audit19::begin("history");
  Network openNet;
  std::string target2 = session.run(openNet);
  check(target2 == "manga-online:/" + online2, "open middle chapter");
  shown12().file = target2.substr(14);
  shown12().page = 3;
  shown12().count = 4;
  requested12() = readProgress(shown12().file);
  check(requested12().page == 3 && requested12().count == 4,
        "saved page on ch2");
  FakeBook book;
  book.name = shown12().file;
  book.count = 4;
  requested12().restore(&book);
  check(book.page == 3, "ch2 restored saved page before navigation");
  bind15(target2);
  check(passage15().enabled, "passage enabled on virtual chapter");

  // Let the next-chapter predictor fetch the index and up to 3 neighbor
  // images without a user turn.
  std::string target3;
  bool navigated = false;
  for (int i = 0; i < 400; ++i) {
    tick15();
    if (adjacent15.prepared == ch3 && adjacent15.images16.size() >= 3)
      break;
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  check(adjacent15.prepared == ch3, "next chapter index anticipated");
  check(adjacent15.images16.size() == 3,
        "next chapter anticipated three images");
  check(statCount("/chapter/nav-three") == 1,
        "anticipated next index fetched once");
  for (int i = 1; i <= 3; ++i)
    check(statCount("/img/nav-three/p" + std::to_string(i) + ".jpg") == 1,
          "anticipated neighbor image fetched once");
  check(statCount("/img/nav-three/p4.jpg") == 0,
        "fourth neighbor image not prefetched");

  passage15().zoom = 2;
  m3::display_calls = 0;
  passage15().request(1, 3, 4, 3);
  check(passage15().edge == 1, "forward edge at final page");
  for (int i = 0; i < 30 && !navigated; ++i) {
    navigated = tick15() == 1;
    if (!navigated) std::this_thread::sleep_for(std::chrono::milliseconds(3));
  }
  check(navigated && session.pos == 2, "moved to next chapter");
  check(m3::display_calls == 0,
        "silent chapter preparation drew no menu frame");
  check(passage15().from == 1 && passage15().entry == 1 &&
            passage15().fast16 && passage15().restoreZoom == 2,
        "transition preserves source position, direction, zoom and fast path");
  check(autoTarget15 == "manga-online:/Online - " + filename(parent, ch3),
        "next target virtual file");
  target3 = autoTarget15;
  std::string openLog = logText("r07.log");
  check(openLog.find("stage=next_chapter") != std::string::npos &&
            openLog.find("dir=1") != std::string::npos,
        "next chapter telemetry");
  check(openLog.find("prepared=1") != std::string::npos &&
            countLines(openLog, "stage=neighbor_cached") >= 3,
        "prepared neighbor cached telemetry");
  check(statCount("/chapter/nav-three") == 1,
        "prepared next index not refetched on navigation");
  // The host harness skips App::TransitionChapter15 and its successful
  // MangaOpenResult callback, so explicitly commit the presented chapter.
  manga_online::CommitPreparedTransition();
  // Restore behavior after forward navigation.
  shown12().file = target3.substr(14);
  shown12().page = 0;
  shown12().count = 4;
  book.name = shown12().file;
  book.count = 4;
  book.page = 9;
  passage15().entry = 1;
  requested12() = readProgress(shown12().file);
  requested12().restore(&book);
  check(book.page == 0, "forward entry restores first page");

  bind15(target3);
  passage15().request(-1, 0, 4, 0);
  check(passage15().edge == -1, "backward edge at first page");
  m3::display_calls = 0;
  const int back = tick15();
  check(back == 1 && session.pos == 1, "moved back to previous chapter");
  check(m3::display_calls == 0,
        "silent backward chapter preparation drew no menu frame");
  check(passage15().from == 2 && passage15().entry == -1,
        "backward transition records source position and direction");
  check(autoTarget15 == "manga-online:/" + online2,
        "previous chapter target virtual file");
  openLog = logText("r07.log");
  check(openLog.find("stage=prev_chapter") != std::string::npos &&
            openLog.find("dir=-1") != std::string::npos,
        "previous chapter telemetry");
  manga_online::CommitPreparedTransition(); // successful back presentation
  // Backward after resume: saved page is still on disk for the chapter and a
  // backward entry opens the last page as expected by passage logic.
  requested12() = readProgress("Online - " + filename(parent, ch2));
  check(requested12().page == 3 && requested12().count == 4,
        "saved page persists after round trip");
  book.name = "Online - " + filename(parent, ch2);
  book.count = 8;
  book.page = 1;
  passage15().entry = -1;
  requested12().restore(&book);
  check(book.page == 7, "backward entry restores last page");
  audit19::finish(0);

  // Local CBZ preference: downloaded chapter opens directly and neighbors
  // resolve to a local file without network access.
  const std::string localParent = seriesUrl("local-series");
  const std::string localChap = chapterUrl("local-one");
  const std::string localName = filename(localParent, localChap);
  const std::string localPath = paths::GetBookDir() + "/" + localName;
  const std::string cmd =
      "cd '" + paths::GetBookDir() + "' && zip -q -j '" + localName + "' '" +
      gJpegPath + "'";
  check(std::system(cmd.c_str()) == 0, "create local cbz");
  check(readFile(localPath).compare(0, 2, "PK") == 0, "local cbz exists");
  resetRuntime();
  configureDirect(localParent, {localChap}, 0);
  audit19::begin("local");
  Network localNet;
  const std::string localTarget = session.run(localNet);
  audit19::finish(0);
  check(localTarget == localName, "local chapter opens without network");
  check(statCount("/chapter/local-one") == 0,
        "local chapter did not fetch index");
  const std::string unzip =
      "unzip -tq '" + localPath + "' >/dev/null 2>&1";
  check(std::system(unzip.c_str()) == 0, "local cbz archive valid");

  const std::string remoteChap = chapterUrl("nav-local-remote");
  saveProgress(localParent, remoteChap, 0, 4);
  resetRuntime();
  configureDirect(localParent, {remoteChap, localChap}, 0, false);
  audit19::begin("history");
  Network navNet;
  const std::string remoteTarget = session.run(navNet);
  check(!remoteTarget.empty(), "remote chapter opened before local neighbor");
  shown12().file = remoteTarget.substr(14);
  shown12().page = 3;
  shown12().count = 4;
  bind15(remoteTarget);
  passage15().request(1, 3, 4, 3);
  const int localStep = tick15();
  check(localStep == 1 && session.pos == 1 &&
            autoTarget15 == localName,
        "neighbor local file preferred over network");
  openLog = logText("r07.log");
  check(openLog.find("neighbor_local_open") != std::string::npos,
        "local neighbor telemetry");
  check(statCount("/chapter/local-one") == 0,
        "local neighbor did not request index");
  audit19::finish(0);
}

void testMenuAptExit(){
 resetRuntime();localeReady=languageReady=contentReady=true;uiLang=locale::Lang::En;contentLanguage=locale::Lang::En;tab=0;shelf=0;hostCloseAtVblank=1;hostPushKey(KEY_R);
 const string target=menu("");const bool homeSafe=target.empty()&&stop&&tab==0&&!hostKeys.empty()&&hostVblankAfterClose==0;
 fprintf(stderr,"home_apt stop=%d tab=%d key_pending=%lu after=%d\n",(int)stop,tab,(unsigned long)hostKeys.size(),hostVblankAfterClose);
 resetRuntime();hostCloseAtVblank=1;hostPushKey(KEY_A);Network gridNet;const string parent=K+"/manga/menu-apt.321";List chapters={parent+"/c1"};int pos=0;
 const int selected=chapterView(parent,chapters,pos,gridNet);
 const bool gridSafe=selected<0&&stop&&!hostKeys.empty()&&hostVblankAfterClose==0;
 fprintf(stderr,"grid_apt selected=%d stop=%d key_pending=%lu after=%d\n",selected,(int)stop,(unsigned long)hostKeys.size(),hostVblankAfterClose);
 resetRuntime();hostApt=false;Network net;string body;
 const bool ok=net.get(chapterUrl("repeat06"),body);
 const bool netSafe=!ok&&stop&&net.h==nullptr&&statCount("/chapter/repeat06")==0;
 fprintf(stderr,"network_apt ok=%d stop=%d handle=%d requests=%d\n",(int)ok,(int)stop,net.h!=nullptr,statCount("/chapter/repeat06"));
 resetRuntime();hostApt=false;hostPushKey(KEY_B);int r=progress(nullptr,0,0,0,0);
 bool progressSafe=r!=0&&stop&&!cancel&&!hostKeys.empty();
 fprintf(stderr,"progress_apt stop=%d cancel=%d key_pending=%lu\n",(int)stop,(int)cancel,(unsigned long)hostKeys.size());
 check(homeSafe&&gridSafe&&netSafe&&progressSafe,"OS close suppresses stale menu/grid input and network initialization");
 puts("PASS menu/grid/network APT exit suppresses stale inputs and work");
}

void testDownloadUiAptExit(){
 resetRuntime();hostApt=false;display("Abriendo",{},0,"","");
 const int closed_display=hostVblankAfterClose;const bool display_stopped=stop;
 resetRuntime();hostApt=false;DownloadProgressInfo closed;downloadManagerFrame(closed,"fixture",0,1,0,0);
 const int closed_manager=hostVblankAfterClose;const bool manager_stopped=stop;
 resetRuntime();hostCloseAtVblank=1;Network net;DownloadProgressInfo progress;progress.parent=K+"/manga/ui-apt.321";
 const string chapter=chapterUrl("repeat06"),file="ui-apt-fixture.cbz";
 auto r=downloadChapterPipeline(net,chapter,file,&progress,progress.parent,false);
 const int after_draw=hostVblankAfterClose;const bool cancelled=r.cancelled&&stop&&!exists(file);
 const int requests=statCount("/chapter/repeat06");
 resetRuntime();hostApt=false;Network already;DownloadProgressInfo none;none.parent=progress.parent;
 auto rr=downloadChapterPipeline(already,chapter,"ui-apt-closed.cbz",&none,none.parent,false);
 const int after_entry=hostVblankAfterClose;const bool entry_cancelled=rr.cancelled&&stop&&!exists("ui-apt-closed.cbz");
 resetRuntime();display("Abriendo",{},0,"","");const bool normal=hostApt&&!stop&&display_calls==1&&hostVblankAfterClose==0;
 fprintf(stderr,"download_ui_after_close display=%d manager=%d after_draw=%d entry=%d stopped=%d/%d cancelled=%d/%d requests=%d normal=%d\n",closed_display,closed_manager,after_draw,after_entry,display_stopped,manager_stopped,cancelled,entry_cancelled,requests,normal);
 check(closed_display==0&&closed_manager==0&&after_draw==0&&after_entry==0&&display_stopped&&manager_stopped&&cancelled&&entry_cancelled&&requests==0&&normal,"download renderer and transfer must stop at OS close without another graphics or network operation");
 puts("PASS download UI close before/during drawing, no network launch, normal rendering intact");
}

void testQueueAptExit(){
 resetRuntime();
 const string parent=K+"/manga/queue-apt.888",chapter=parent+"/c1",file=filename(parent,chapter);
 vector<multidownload::QueueItem> input={multidownload::QueueItem{parent,chapter}};
 static int calls=0;calls=0;
 testQueueAttempt03=+[]()->DownloadResult{DownloadResult r;++calls;if(calls==1){r.transient=true;hostCloseAtVblank=1;}else r.cancelled=true;return r;};
 Network net;runMultiDownload(net,parent,input);
 testQueueAttempt03=nullptr;
 fprintf(stderr,"queue_apt_attempts=%d after_close_vblanks=%d stop=%d\n",calls,hostVblankAfterClose,(int)stop);
 auto q=loadQueueForParent(parent);
 check(!hostApt&&calls==1&&hostVblankAfterClose==0&&stop&&!downloadTouchCancel&&q.size()==1&&q[0].chapter==chapter&&!exists(file),
       "OS closure on retry screen prevents second transfer and preserves pending queue");
 resetRuntime();calls=0;
 testQueueAttempt03=+[]()->DownloadResult{++calls;DownloadResult r;r.cancelled=true;return r;};
 hostApt=false;runMultiDownload(net,parent,input);testQueueAttempt03=nullptr;
 q=loadQueueForParent(parent);
 check(calls==0&&hostVblankAfterClose==0&&stop&&!downloadTouchCancel&&q.size()==1&&q[0].chapter==chapter,
       "OS already closed: no transfer, no graphics, pending queue intact");
 hostApt=true;stop=false;cancel=false;
 puts("PASS download queue APT close before attempt and during retry screen");
}

void testQueueRecovery03(){
 resetRuntime();const string parent="https://mangakatana.com/manga/queue-one.123",other="https://mangakatana.com/manga/queue-other.456";
 const string bad="M3QUEUE\t1\ntruncated",good="M3QUEUE\t1\n"+parent+"\t"+parent+"/c1\n"+other+"\t"+other+"/c2\n";
 check(writeSyncedText(path("downqueue"),bad)&&writeSyncedText(path("downqueue.old"),good),"queue recovery fixtures written");
 string damaged,backup;check(queueRecoveryData03(damaged,backup)&&damaged==bad&&backup==good,"valid backup discovered without mutation");
 check(writeSyncedText(path("downqueue.corrupt"),"preserve prior damaged copy")&&!recoverQueueBackup03(),"existing forensic copy never overwritten");
 check(fileMatchesText(path("downqueue"),bad)&&fileMatchesText(path("downqueue.old"),good),"refused recovery preserves both");
 remove(path("downqueue.corrupt").c_str()); // disposable fixture only
 check(recoverQueueBackup03(),"explicit recovery completes");
 check(fileMatchesText(path("downqueue"),good)&&fileMatchesText(path("downqueue.old"),good)&&fileMatchesText(path("downqueue.corrupt"),bad),"valid queue and original preserved");
 check(loadQueueForParent(parent).size()==1&&loadQueueForParent(other).size()==1,"both series restored");
 check(replaceQueueForParent(parent,{})&&loadQueueForParent(parent).empty()&&loadQueueForParent(other).size()==1,"only requested series removed after recovery");
 check(!recoverQueueBackup03(),"healthy queue never replaced by recovery");
 const string nonsense="M3QUEUE\t1\nhttps://invalid.example/manga/1\thttps://invalid.example/chapter/1\n";
 check(writeSyncedText(path("downqueue"),nonsense),"semantic-invalid fixture written");bool invalid=false;
 check(loadQueueForParent(parent,&invalid).empty()&&invalid,"unrecognised provider queue treated as invalid, not silently empty");
 check(fileMatchesText(path("downqueue"),nonsense),"unrecognised queue preserved");
}

void testSourceReportPrivacy() {
 resetRuntime();
 const string bases[2]={K,P}; Probe23 rows[2];
 rows[0].tested=true; rows[0].ok=false; rows[0].state="Error TLS";
 check(sourceHint03(rows,2)==SourceHint03::Clock,"TLS suggests clock rather than assuming wifi");
 rows[0].state="No disponible";rows[0].curl=CURLE_COULDNT_RESOLVE_HOST;
 check(sourceHint03(rows,2)==SourceHint03::Network,"DNS suggests network");
 rows[0].curl=0;rows[0].status=503;rows[0].state="Error HTTP";
 check(sourceHint03(rows,2)==SourceHint03::Provider,"provider HTTP status suggests alternate source");
 rows[0].status=0;rows[0].state="Error TLS";rows[0].curl=CURLE_PEER_FAILED_VERIFICATION;
 check(exportSourceReport03(bases,rows,2),"TLS hint report");
 check(readFile("sdmc:/3ds/manga3ds/source-diagnostics.txt").find("Suggested check: check-clock-tls")!=string::npos,"TLS hint recorded");
 rows[0].tested=true; rows[0].ok=false; rows[0].stage="Imagen"; rows[0].state="Lenta"; rows[0].status=200; rows[0].curl=CURLE_OPERATION_TIMEDOUT; rows[0].ms=7000;
 session.parent="https://private.invalid/manga/Private-Title"; err="PRIVATE_TOKEN";
 check(exportSourceReport03(bases,rows,2),"source report written and checked");
 const string r=readFile("sdmc:/3ds/manga3ds/source-diagnostics.txt");
 check(r.find("Provider: K\nStage: Imagen\nResult: Lenta\nHTTP: 200")!=string::npos,"tested provider health exported");
 check(r.find("Provider: P\nResult: untested")!=string::npos,"untested provider distinguished");
 check(r.find("private.invalid")==string::npos && r.find("Private-Title")==string::npos && r.find("PRIVATE_TOKEN")==string::npos && r.find("http://")==string::npos && r.find("https://")==string::npos && r.find("sdmc:")==string::npos,"diagnostic excludes personal activity, URLs and internal paths");
 // Session report is independent of internet availability and does not run
 // any provider requests. Exercise real lifecycle marker operations as well.
 const string marker=path("session-status");
 remove(marker.c_str());recordSessionStart03(marker);
 check(string(previousExit03)=="unknown"&&exitMarkerWritten03,"first launch unknown");
 check(exportSessionReport03(),"first launch local diagnostic");
 check(readFile(path("session-report.txt")).find("Previous app session: unknown")!=string::npos,"unknown exported");
 recordSessionStart03(marker);
 check(string(previousExit03)=="unclean"&&exitMarkerWritten03,"interrupted session detected");
 check(exportSessionReport03(),"unclean local diagnostic");
 const string local=readFile(path("session-report.txt"));
 check(local.find("Previous app session: unclean")!=string::npos&&local.find("does not prove a crash")!=string::npos,"unclean marker not crash attribution");
 check(local.find("private.invalid")==string::npos&&local.find("Private-Title")==string::npos&&local.find("PRIVATE_TOKEN")==string::npos&&local.find("sdmc:")==string::npos,"session report privacy");
 check(recordSessionEnd03(marker,true),"normal exit marker written");recordSessionStart03(marker);
 check(string(previousExit03)=="clean"&&exportSessionReport03(),"clean prior session exported");
 check(readFile(path("session-report.txt")).find("Previous app session: clean")!=string::npos,"clean report");
 check(recordSessionEnd03(marker,true,true,false),"system exit marker written");recordSessionStart03(marker);
 check(string(previousExit03)=="system-exit"&&exportSessionReport03(),"system-requested exit exported");
 check(readFile(path("session-report.txt")).find("Previous app session: system-exit")!=string::npos,"system exit report");
 check(recordSessionEnd03(marker,true,false,false),"unclassified return marker written");recordSessionStart03(marker);
 check(string(previousExit03)=="unclassified-return"&&exportSessionReport03(),"unclassified return exported");
 check(readFile(path("session-report.txt")).find("Previous app session: unclassified-return")!=string::npos,"unclassified report");
 check(recordSessionEnd03(marker,false),"startup error marker written");recordSessionStart03(marker);
 check(string(previousExit03)=="startup-error"&&exportSessionReport03(),"startup error exported");
 check(writeSyncedText(marker,"corrupt")&&fileMatchesText(marker,"corrupt"),"invalid marker fixture");recordSessionStart03(marker);
 check(string(previousExit03)=="unknown"&&exportSessionReport03(),"invalid marker is unknown");

}

void testProgressReadGuard15(){
 resetRuntime();const string path0=progressPath(),backup=path0+".old";
 const string parent="https://mangakatana.com/manga/fixture-one.111",chapter=parent+"/c1";
 prog::Record a;a.workKey=workIdentityKey(parent);a.chapterUrl=chapter;a.provider='K';a.file="Online - fixture-one.cbz";a.page=5;a.count=10;a.stamp=2000;a.evidence="fixture";
 prog::Record b=a;b.workKey="another-work";b.chapterUrl="https://mangakatana.com/manga/fixture-two.222/c1";b.file="Online - fixture-two.cbz";b.page=7;b.stamp=2500;
 const string primary=prog::Serialize({a,b});a.page=1;a.stamp=1000;const string stale=prog::Serialize({a});
 check(writeSyncedText(path0,primary)&&writeSyncedText(backup,stale),"primary and stale backup fixtures");
 auto&available=network_buffer_guard::TestAvailableBytes();available.store(network_buffer_guard::kSpareHeapBytes);
 sharedProgLoaded=false;sharedProgRetryAt=0;
 check(!loadSharedProgress()&&!sharedProgLoaded&&sharedProgCache.empty(),"low heap not mistaken for empty/stale database");
 check(!recordLogical(parent,chapter,6,10,"return"),"shared write refused while unreadable");
 check(fileMatchesText(path0,primary)&&fileMatchesText(backup,stale),"guard leaves both on-disk databases unchanged");
 // The independent legacy bookmark remains writable even if shared progress
 // cannot be loaded; use a distinct page marker, then drain the real writer.
 pendingKey05="page-guard-fixture";pendingMark05={"Online - fixture-one.cbz","6","10","3000"};
 pendingLogParent21=parent;pendingLogChapter21=chapter;pendingLogPage21=6;pendingLogCount21=10;
 deferReturnPersist15();persistDrainReturnMain();
 check(fileMatchesText(path("page-guard-fixture"),"Online - fixture-one.cbz\n6\n10\n3000\n"),"legacy bookmark persisted while shared unavailable");
 check(fileMatchesText(path0,primary)&&fileMatchesText(backup,stale),"deferred return never writes stale shared rows");
 available.store(UINT64_MAX);sharedProgRetryAt=0;
 check(loadSharedProgress()&&sharedProgLoaded&&sharedProgCache.size()==2,"retry loads authoritative primary");
 check(recordLogical(parent,chapter,6,10,"return"),"shared update after recovery");
 vector<prog::Record> rows;vector<string> bad;const string updated=readFile(path0);
 check(prog::Parse(updated,rows,bad)&&bad.empty()&&rows.size()==2&&fileMatchesText(backup,primary),"new save preserves other record and verified prior primary");
 // A corrupt primary is not replaced if its exact original cannot be saved.
 check(writeSyncedText(path0,"corrupt primary"),"corrupt primary fixture");
 for(int n=1;n<=10;++n)check(writeSyncedText(path0+".corrupt"+(n==1?string():"."+to_string(n)),"older distinct damage"),"occupied corruption slot");
 sharedProgLoaded=false;sharedProgRetryAt=0;
 check(!loadSharedProgress()&&!recordLogical(parent,chapter,8,10,"return"),"no overwrite when corrupt preservation fails");
 check(fileMatchesText(path0,"corrupt primary")&&fileMatchesText(backup,primary),"corrupt primary and backup remain intact");
 remove((path0+".corrupt.10").c_str());sharedProgRetryAt=0;
 check(mkdir((path0+".restore.new").c_str(),0700)==0,"blocked restore fixture");
 check(!loadSharedProgress()&&!sharedProgLoaded&&fileMatchesText(path0,"corrupt primary")&&fileMatchesText(backup,primary),"restore failure leaves good backup and damaged primary");
 rmdir((path0+".restore.new").c_str());sharedProgRetryAt=0;
 check(loadSharedProgress()&&sharedProgCache.size()==2&&fileMatchesText(path0+".corrupt.10","corrupt primary")&&fileMatchesText(path0,primary)&&fileMatchesText(backup,primary),"preservation then validated backup restored without rotation");
 check(recordLogical(parent,chapter,8,10,"return"),"record after verified recovery");
 // A formerly tiny-looking malformed record could allocate tens of MiB in
 // temporary field strings. The entire damaged database is preserved.
 const string malformed="M3PROG\t1\n"+string(512*1024,'\t')+"\n";
 const string good=readFile(path0);check(writeSyncedText(backup,good)&&writeSyncedText(path0,malformed),"delimiter-heavy damage fixture");
 for(int n=1;n<=10;++n)remove((path0+".corrupt"+(n==1?string():"."+to_string(n))).c_str());
 sharedProgLoaded=false;sharedProgRetryAt=0;
 check(loadSharedProgress()&&sharedProgCache.size()==2&&fileMatchesText(path0+".corrupt",malformed)&&fileMatchesText(path0,good)&&fileMatchesText(backup,good),"bounded parse rejects full abnormal row, preserves original and restores valid backup");

}

void testSharedStampRecovery(){
 resetRuntime();const string file=progressPath(),old=file+".old";
 const string parent=K+"/manga/stamp-fixture.777",c1=parent+"/c1",c2=parent+"/c2";
 prog::Record a;a.workKey=workIdentityKey(parent);a.chapterUrl=c1;a.provider='K';a.file="Online - "+filename(parent,c1);a.page=1;a.count=4;a.stamp=UINT64_MAX;a.evidence="bookmark";
 prog::Record b=a;b.chapterUrl=c2;b.file="Online - "+filename(parent,c2);b.page=2;b.stamp=2000;
 prog::Record prior=b;prior.page=1;prior.stamp=1000;
 const string raw=prog::Serialize({a,b}),backup=prog::Serialize({prior});
 check(writeSyncedText(file,raw)&&writeSyncedText(old,backup),"future-stamp damage with valid older backup");
 sharedProgLoaded=false;sharedProgRetryAt=0;sharedProgClock=UINT64_MAX;
 check(loadSharedProgress(),"partially damaged stamp recovered");
 auto first=lookupShared(parent,c1);prog::Record latest;
 check(first.found&&first.rec.page==1&&first.rec.stamp==0&&latestSharedForWork(parent,latest)&&latest.chapterUrl==c2&&latest.stamp==2000,"impossible stamp preserves page but cannot outrank dated progress");
 check(fileMatchesText(file,prog::Serialize(sharedProgCache))&&fileMatchesText(file+".corrupt",raw)&&fileMatchesText(old,backup),"normalized exact primary with original preserved and old backup untouched");
 check(recordLogical(parent,c1,3,4,"return"),"new progress after suspect stamp");
 auto next=lookupShared(parent,c1);check(next.found&&next.rec.page==3&&next.rec.stamp>2000&&next.rec.stamp<=prog::kMaxProgressStamp,"monotonic clock stays sane");
 sharedProgClock=UINT64_MAX;check(progressNow()<=prog::kMaxProgressStamp,"poisoned RAM clock cannot wrap");
 sharedProgClock=prog::kMaxProgressStamp;check(progressNow()==prog::kMaxProgressStamp,"saturation never wraps");
 sharedProgClock=0;
 // Partial damage must fail closed if no safe preservation slot exists.
 for(int i=1;i<=10;++i)check(writeSyncedText(file+".corrupt"+(i==1?string():"."+to_string(i)),"occupied "+to_string(i)),"occupied corrupt slot");
 check(writeSyncedText(file,raw)&&writeSyncedText(old,backup),"restore suspect fixture");
 sharedProgLoaded=false;sharedProgRetryAt=0;
 check(!loadSharedProgress()&&!sharedProgLoaded&&fileMatchesText(file,raw)&&fileMatchesText(old,backup),"unpreservable partial damage blocks writes");
 remove((file+".corrupt.10").c_str());sharedProgRetryAt=0;
 check(mkdir((file+".restore.new").c_str(),0700)==0&&writeSyncedText(file+".restore.new/blocked","x"),"block normalization temp");
 check(!loadSharedProgress()&&fileMatchesText(file,raw)&&fileMatchesText(old,backup)&&fileMatchesText(file+".corrupt.10",raw),"failed normalization leaves original and valid backup");
 check(remove((file+".restore.new/blocked").c_str())==0&&rmdir((file+".restore.new").c_str())==0,"restore writable temp");
 sharedProgRetryAt=0;check(loadSharedProgress()&&fileMatchesText(old,backup),"normalize after SD recovery");
 // A header with no valid rows is not proof of empty progress.
 const string allBad="M3PROG\t1\nbroken row\n";
 check(writeSyncedText(file,allBad)&&writeSyncedText(old,backup),"fully invalid row fixture");
 remove((file+".corrupt.9").c_str());sharedProgLoaded=false;sharedProgRetryAt=0;
 check(loadSharedProgress()&&fileMatchesText(file,backup)&&fileMatchesText(old,backup)&&fileMatchesText(file+".corrupt.9",allBad),"fully malformed primary recovers valid backup, preserving damage");
}
void testProgressConflictWrite(){
 resetRuntime();
 const string parent=K+"/manga/conflict-fixture.777",c1=parent+"/c1";
 prog::Record a;a.workKey=logicalWorkKey(parent);a.chapterUrl=c1;a.provider='K';
 a.file="Online - "+filename(parent,c1);a.page=1;a.count=4;a.stamp=2000;a.evidence="return";
 auto b=a;b.page=2;
 const string raw=prog::Serialize({a,b});const string file=progressPath();
 check(writeSyncedText(file,raw),"equal stamp fixture");sharedProgLoaded=false;sharedProgRetryAt=0;
 check(loadSharedProgress()&&lookupShared(parent,c1).ambiguous,"initial progress conflict recognized");
 // The first row already matches the new read. It used to skip this save,
 // leaving the ambiguity forever even after explicit new reading evidence.
 check(recordLogical(parent,c1,1,4,"return"),"fresh read resolves old conflict");
 auto sh=lookupShared(parent,c1);
 check(sh.found&&!sh.ambiguous&&sh.rec.page==1&&sh.rec.stamp>2000,"explicit new read becomes the unique newest record");
 check(fileMatchesText(file+".old",raw),"old conflicting rows preserved in backup");
 const string stable=readFile(file);
 check(recordLogical(parent,c1,1,4,"return")&&fileMatchesText(file,stable),"unchanged current progress skips write");
 // Reversed ordering and same-provider number-equivalent distinct URL.
 const string ca=parent+"/c01";
 auto alias=a;alias.chapterUrl=ca;alias.page=3;alias.file="Online - "+filename(parent,ca);alias.stamp=sh.rec.stamp+10;
 auto first=sh.rec;first.stamp=sh.rec.stamp;
 const string raw2=prog::Serialize({alias,first});
 check(writeSyncedText(file,raw2),"alias history fixture");sharedProgLoaded=false;sharedProgRetryAt=0;
 check(loadSharedProgress()&&recordLogical(parent,c1,0,4,"return"),"explicit exact chapter update");
 const auto exact=lookupShared(parent,c1);
 check(exact.found&&exact.rec.chapterUrl==c1&&exact.rec.page==0&&exact.rec.stamp>alias.stamp,"new exact URL wins");
 bool kept=false;for(const auto&r:sharedProgCache)if(r.chapterUrl==ca&&r.page==3&&r.stamp==alias.stamp)kept=true;
 check(kept&&fileMatchesText(file+".old",raw2),"distinct alias preserved and backup exact");
}

void testProgressChapterTie(){
 resetRuntime();
 const string parent=K+"/manga/chapter-tie.888",c1=parent+"/c1",c2=parent+"/c2",c3=parent+"/c3";
 const List chapters={c1,c2,c3};
 auto record=[&](const string&c,unsigned long long stamp){
  prog::Record r;r.workKey=logicalWorkKey(parent);r.chapterUrl=c;r.provider=providerOf(c);
  r.file="Online - fixture.cbz";r.page=1;r.count=4;r.stamp=stamp;r.evidence="bookmark";return r;
 };
 const auto a=record(c1,2000),b=record(c2,2000),older=record(c3,1000);
 sharedProgLoaded=true;sharedProgCache={a,b,older};
 prog::Record latest;bool conflict=false;
 check(!latestSharedForWork(parent,latest,&conflict)&&conflict&&logicalChapterIndex(parent,chapters)==-1,"equal stamp distinct available chapters reject automatic choice");
 std::reverse(sharedProgCache.begin(),sharedProgCache.end());
 check(!latestSharedForWork(parent,latest,&conflict)&&conflict&&logicalChapterIndex(parent,chapters)==-1,"tie independent of row order");
 auto alias=record(P+"/chapters/1-2/fixture-chapter-1",2000);
 sharedProgCache={a,alias,older};
 check(!latestSharedForWork(parent,latest,&conflict)&&conflict&&logicalChapterIndex(parent,chapters)==0,"two providers map the same chapter without a direct-history shortcut");
 auto unavailable=record(parent+"/c99",2000);
 sharedProgCache={a,unavailable,older};
 check(logicalChapterIndex(parent,chapters)==-1,"newest tie partly unavailable cannot choose blindly");
 sharedProgCache={unavailable,older};
 check(logicalChapterIndex(parent,chapters)==2,"uniquely unavailable latest can fall back to older available chapter");
 auto newer=b;newer.stamp=3000;
 sharedProgCache={a,b,older,newer};
 check(latestSharedForWork(parent,latest,&conflict)&&!conflict&&latest.chapterUrl==c2&&logicalChapterIndex(parent,chapters)==1,"unique latest wins despite older conflict");
}

void testResumeMarkerGuard(){
 resetRuntime();
 const string parent=K+"/manga/resume-guard.765",c1=parent+"/c1",c2=parent+"/c2";
 const string key="resume"+idof(parent),file=path(key),old=file+".old";
 const List legacy={parent,"legacy-name.cbz"},good={parent,filename(parent,c2),c2},next={parent,filename(parent,c1),c1};
 const string goodRaw=serializeList15(good),legacyRaw=serializeList15(legacy);
 check(writeSyncedText(file,legacyRaw)&&load(key)==legacy,"legacy two-line resume remains valid");memo04.erase(key);
 const string badRaw=parent+"\nwrong.cbz\nhttps://mangakatana.com/manga/wrong.99/c1\n";
 check(writeSyncedText(file,badRaw)&&writeSyncedText(old,goodRaw),"wrong series chapter corrupt fixture");
 check(load(key)==good&&fileMatchesText(file,goodRaw)&&fileMatchesText(old,goodRaw)&&fileMatchesText(file+".corrupt",badRaw),"validated resume backup recovered and exact corruption preserved");
 check(save(key,next)&&load(key)==next&&fileMatchesText(old,goodRaw),"new durable resume preserves validated backup");
 for(const auto&bad:List{parent+"\n../../bad.cbz\n"+c1+"\n",parent+"\nwrong.cbz\n"+c1+"\nextra\n",parent+"\nwrong.cbz\n"+c1+"\n\n",string("junk\n")+legacyRaw}){
  List rows;check(!parseResumeText15(bad,key,rows),"strict malformed resume rejected");
 }
 check(!save(key,{parent,"../bad.cbz",c1}),"malformed write refused");
 check(writeSyncedText(file,string(8192,'x')),"oversized fixture");memo04.erase(key);
 check(load(key).empty()&&!save(key,next)&&fileMatchesText(file,string(8192,'x'))&&fileMatchesText(old,goodRaw),"oversized primary not read or overwritten");
 check(writeSyncedText(file,badRaw),"restore corrupt fixture");memo04.erase(key);
 // Existing .corrupt holds identical bad bytes, choose a new distinct bad record.
 const string bad2=parent+"\nwrong.cbz\n";
 // A two-line legacy record is valid; use explicitly malformed third row.
 const string damage=bad2+"not-a-chapter\n";
 check(writeSyncedText(file,damage),"new distinct corrupt record");
 for(int n=1;n<=10;++n)check(writeSyncedText(file+".corrupt"+(n==1?string():"."+to_string(n)),"older damage"),"occupied preservation slot");
 check(load(key)==good&&!save(key,next)&&fileMatchesText(file,damage)&&fileMatchesText(old,goodRaw),"read-only valid backup and write refused when preservation blocked");
 check(remove((file+".corrupt.10").c_str())==0,"free slot");
 check(load(key)==good&&fileMatchesText(file,goodRaw)&&fileMatchesText(old,goodRaw)&&fileMatchesText(file+".corrupt.10",damage),"verified recovery after SD availability");
 const vector<pair<string,string>> providers={
  {K+"/manga/fixture.321",K+"/manga/fixture.321/c1"},
  {P+"/manga/123/fixture",P+"/chapters/123-10010000/fixture-chapter-1"},
  {L+"/manga/ABCDEF/fixture",L+"/leer/ABCDEF/fixture/1"},
  {I+"/ver/manga/fixture/5cc13fca-2e10-41e7-bbca-d70353d6a55a",I+"/ver/manga/fixture/5cc13fca-2e10-41e7-bbca-d70353d6a55a/1cc13fca-2e10-41e7-bbca-d70353d6a55a"},
  {RSITE+"/titles/fixture",RSITE+"/manga/fixture/1-101"},
  {MSITE+"/manga/fixture",MSITE+"/manga/fixture/1-1"}};
 for(const auto&v:providers){
  const string k="resume"+idof(v.first);const List rows={v.first,filename(v.first,v.second),v.second};
  check(save(k,rows),"six provider resume write");memo04.erase(k);
  check(load(k)==rows,"six provider resume read exact");
 }
}
void testRefMarkerGuard(){
 resetRuntime();
 const string parent=K+"/manga/ref-guard.765",c1=parent+"/c1",c2=parent+"/c2",wrong=K+"/manga/wrong.99";
 const string book=filename(parent,c2),key="ref"+idof(book),file=path(key),old=file+".old";
 const List legacy={parent},good={parent,c2},next={parent,c1};
 const string goodRaw=serializeList15(good),legacyRaw=serializeList15(legacy);
 check(writeSyncedText(file,legacyRaw)&&load(key)==legacy,"legacy parent-only reference remains valid");
 const string badRaw=wrong+"\n"+c2+"\n";
 check(writeSyncedText(file,badRaw)&&writeSyncedText(old,goodRaw),"misassociated chapter corrupt reference fixture");
 bool primary=false;
 check(load(key,&primary)==good&&primary&&fileMatchesText(file,goodRaw)&&fileMatchesText(old,goodRaw)&&fileMatchesText(file+".corrupt",badRaw),"validated ref backup restored and corruption preserved");
 owners.clear();check(owner(book)==parent,"recovered owner used for local file");
 check(save(key,next)&&load(key)==next&&fileMatchesText(old,goodRaw),"new durable ref retains validated backup");
 check(!save(key,{wrong,wrong+"/c1"})&&fileMatchesText(file,serializeList15(next))&&fileMatchesText(old,goodRaw),"different valid owner not overwritten");
 libraryReady=true;libraryUnified.works.clear();
 check(mig::AttachDownload(libraryUnified,book,parent,c1),"library current ref fixture");
 const string libBefore=uid::SerializeLibrary(libraryUnified);
 remember(book,wrong,wrong+"/c1");
 check(owner(book)==parent&&uid::SerializeLibrary(libraryUnified)==libBefore&&fileMatchesText(file,serializeList15(next)),"failed collision write cannot change owner or unified library");
 check(!save(key,{parent,wrong+"/c1"}),"mismatched chapter write refused");
 for(const auto&bad:List{string("local.cbz\n")+parent+"\n",parent+"\n"+c1+"\nextra\n",parent+"\n"+c1+"\n\n"}){
  List rows;check(!parseRefText15(bad,rows),"strict malformed ref rejected");
 }
 check(writeSyncedText(file,string(8192,'x')),"oversized ref fixture");
 check(load(key).empty()&&!save(key,next)&&fileMatchesText(file,string(8192,'x'))&&fileMatchesText(old,goodRaw),"oversized primary not read or overwritten");
 const string damage=parent+"\nwrong\n";check(writeSyncedText(file,damage),"new distinct corrupt ref");
 for(int n=1;n<=10;++n)check(writeSyncedText(file+".corrupt"+(n==1?string():"."+to_string(n)),"older damage"),"occupied preservation slot");
 primary=false;check(load(key,&primary)==good&&!primary&&!save(key,next)&&fileMatchesText(file,damage)&&fileMatchesText(old,goodRaw),"read-only valid backup and write refused when preservation blocked");
 check(remove((file+".corrupt.10").c_str())==0,"free slot");
 primary=false;check(load(key,&primary)==good&&primary&&fileMatchesText(file,goodRaw)&&fileMatchesText(old,goodRaw)&&fileMatchesText(file+".corrupt.10",damage),"verified restore after preservation unblocked");
 const vector<pair<string,string>> providers={
  {K+"/manga/fixture.321",K+"/manga/fixture.321/c1"},
  {P+"/manga/123/fixture",P+"/chapters/123-10010000/fixture-chapter-1"},
  {L+"/manga/ABCDEF/fixture",L+"/leer/ABCDEF/fixture/1"},
  {I+"/ver/manga/fixture/5cc13fca-2e10-41e7-bbca-d70353d6a55a",I+"/ver/manga/fixture/5cc13fca-2e10-41e7-bbca-d70353d6a55a/1cc13fca-2e10-41e7-bbca-d70353d6a55a"},
  {RSITE+"/titles/fixture",RSITE+"/manga/fixture/1-101"},
  {MSITE+"/manga/fixture",MSITE+"/manga/fixture/1-1"}};
 for(const auto&v:providers){
  const string k="ref"+idof(filename(v.first,v.second));const List rows={v.first,v.second};
  check(save(k,rows)&&load(k)==rows,"six provider exact ref write/read");
 }
}
void testDownloadIdentityRepair(){
 resetRuntime();
 const string parent=K+"/manga/canonical-fixture.765",c1=parent+"/c1",c2=parent+"/c2",wrong=K+"/manga/wrong.99";
 const string book=filename(parent,c2),key="ref"+idof(book),ref=path(key),libPath=path("libraryV2");
 auto make=[&](const string&id,const string&url,const string&chapter){
  uid::Work w;w.id=id;w.lang=Lang::En;w.canonicalTitle=id;w.normKey=id;uid::Ref r;r.url=url;r.provider='K';r.slug=id;w.refs.push_back(r);w.history={url};w.favorites={url};w.downloads={book};w.downloadUrls={chapter};return w;
 };
 uid::Library initial;initial.works["W-right"]=make("W-right",parent,c1);initial.works["W-wrong"]=make("W-wrong",wrong,wrong+"/c99");
 auto expected=initial;expected.works["W-right"].downloadUrls={c2};expected.works["W-wrong"].downloads.clear();expected.works["W-wrong"].downloadUrls.clear();
 const string raw=uid::SerializeLibrary(initial),fixed=uid::SerializeLibrary(expected);
 check(writeSyncedText(paths::GetBookDir()+"/"+book,"local CBZ fixture")&&writeSyncedText(libPath,raw),"canonical file and duplicate library fixture");
 const string good=serializeList15({parent,c2}),bad=serializeList15({wrong,c2});
 check(writeSyncedText(ref,bad)&&writeSyncedText(ref+".old",good),"damaged ref has validated canonical backup");
 libraryReady=false;libraryUnified=uid::Library();owners.clear();memo04.clear();unifiedAlternates.clear();
 initUnifiedLibrary();
 check(libraryReady&&uid::SerializeLibrary(libraryUnified)==fixed&&fileMatchesText(libPath,fixed)&&fileMatchesText(libPath+".old",raw),"actual startup repairs only verified D identity and exact prior backup");
 check(fileMatchesText(ref,good)&&fileMatchesText(ref+".old",good)&&fileMatchesText(ref+".corrupt",bad),"canonical proof recovered and original ref preserved");
 check(fileMatchesText(paths::GetBookDir()+"/"+book,"local CBZ fixture"),"actual local file unchanged");
 check(writeSyncedText(libPath,raw)&&writeSyncedText(ref,bad),"reset stale library and damaged ref");
 for(int n=1;n<=10;++n)check(writeSyncedText(ref+".corrupt"+(n==1?string():"."+to_string(n)),"older damage"),"occupied slots");
 libraryReady=false;libraryUnified=uid::Library();owners.clear();memo04.clear();
 initUnifiedLibrary();
 check(libraryReady&&uid::SerializeLibrary(libraryUnified)==raw&&fileMatchesText(libPath,raw)&&fileMatchesText(ref,bad)&&fileMatchesText(ref+".old",good),"read-only ref backup cannot remove or change persisted download association");
 check(remove((ref+".corrupt.10").c_str())==0,"free safe preservation slot");
 libraryReady=false;libraryUnified=uid::Library();owners.clear();memo04.clear();
 initUnifiedLibrary();
 check(libraryReady&&uid::SerializeLibrary(libraryUnified)==fixed&&fileMatchesText(libPath,fixed)&&fileMatchesText(libPath+".old",raw),"next startup safely corrects after primary recovery");
}
void testLegacyListGuard(){
 resetRuntime();
 const string file=path("saved"),backup=file+".old";
 List large;for(int i=1;i<=1205;++i)large.push_back(K+"/manga/favorite-"+to_string(i)+"."+to_string(i));
 const string raw=serializeList15(large);
 check(writeSyncedText(file,raw),"large favorites fixture");
 bool complete=false;check(load("saved",&complete)==large&&complete,"all 1205 entries read without truncation");
 auto more=large;more.push_back(K+"/manga/extra.777");
 check(save("saved",more)&&fileMatchesText(file,serializeList15(more))&&fileMatchesText(backup,raw),"adding favorite preserves entire tail and exact backup");
 const List current={large[1],large[2]},old={large[0],large[1]};
 const string malformed=current[0]+"\nhttps://invalid.invalid/not-a-series\n"+current[1]+"\n",oldRaw=serializeList15(old);
 check(writeSyncedText(file,malformed)&&writeSyncedText(backup,oldRaw),"partial corrupt favorites fixture");memo04.erase("saved");
 complete=false;check(load("saved",&complete)==current&&complete&&fileMatchesText(file,serializeList15(current))&&fileMatchesText(backup,oldRaw)&&fileMatchesText(file+".corrupt",malformed),"salvage current valid rows exactly, preserve raw and old backup");
 memo04.erase("saved");const string damage="https://invalid.invalid/no\n";
 check(writeSyncedText(file,damage)&&writeSyncedText(backup,oldRaw),"fully corrupt primary with valid backup");
 for(int n=1;n<=10;++n)check(writeSyncedText(file+".corrupt"+(n==1?string():"."+to_string(n)),"older damage"),"occupied slots");
 complete=false;check(load("saved",&complete)==old&&!complete&&!save("saved",more)&&fileMatchesText(file,damage)&&fileMatchesText(backup,oldRaw),"blocked corruption preservation read-only backup and refused write");
 check(remove((file+".corrupt.10").c_str())==0,"free safe preservation slot");memo04.erase("saved");
 complete=false;check(load("saved",&complete)==old&&complete&&fileMatchesText(file,oldRaw)&&fileMatchesText(backup,oldRaw)&&fileMatchesText(file+".corrupt.10",damage),"valid backup restored after preservation unblocked");
 memo04.erase("saved");check(writeSyncedText(file,""),"valid empty favorites primary");
 complete=false;check(load("saved",&complete).empty()&&complete&&fileMatchesText(file,"")&&fileMatchesText(backup,oldRaw),"empty valid list does not resurrect older favorites");
 check(save("saved",{large[0]})&&fileMatchesText(backup,""),"new favorite after empty list retains exact empty backup");
 memo04.erase("saved");check(writeSyncedText(file,damage)&&remove((file+".corrupt.9").c_str())==0,"corruption following intentional clear");
 complete=false;check(load("saved",&complete).empty()&&complete&&fileMatchesText(file,"")&&fileMatchesText(backup,""),"empty backup recovery never resurrects deleted favorites");
 memo04.erase("saved");check(writeSyncedText(file,raw),"restore primary before low-heap case");
 auto&available=network_buffer_guard::TestAvailableBytes();available.store(network_buffer_guard::kSpareHeapBytes);
 complete=false;check(load("saved",&complete).empty()&&!complete&&!save("saved",more)&&fileMatchesText(file,raw),"low heap never permits partial overwrite");
 available.store(UINT64_MAX);memo04.erase("saved");
 string tooMany;for(size_t n=0;n<kLegacyListRows15+1;++n)tooMany+=large[n%large.size()]+"\n";
 check(writeSyncedText(file,tooMany),"over-cap favorites fixture");
 complete=false;check(load("saved",&complete).empty()&&!complete&&!save("saved",more)&&fileMatchesText(file,tooMany),"over-cap list not truncated or overwritten");
 // Guarded list was consulted even when unreadable/oversized. The old
 // migration fallback must not bypass that guard and adopt partial input.
 uid::Library seed;uid::Work w;w.id="W-keep";w.lang=Lang::En;w.normKey="keep";w.canonicalTitle="Keep";
 uid::Ref r;r.url=K+"/manga/keep.987";r.provider='K';r.slug="keep";w.refs.push_back(r);seed.works[w.id]=w;
 const string before=uid::SerializeLibrary(seed);check(writeSyncedText(path("libraryV2"),before),"existing library remains authoritative");
 libraryReady=false;libraryUnified=uid::Library();owners.clear();memo04.clear();unifiedAlternates.clear();
 initUnifiedLibrary();
 check(libraryReady&&uid::SerializeLibrary(libraryUnified)==before&&fileMatchesText(path("libraryV2"),before)&&fileMatchesText(file,tooMany),"migration cannot reread oversized list behind guarded loader");
 const List legacyHistory={"LocalFixture.cbz",large[0]};
 check(save("history",legacyHistory),"safe local legacy filename history");memo04.erase("history");check(load("history")==legacyHistory,"history exact local and series");
}
#include "refscan_before.inc"
void testChapterCatalogCacheGuard(){
 resetRuntime();
 const string parent=K+"/manga/chapter-catalog.999",key="index15"+idof(parent),file=path(key);
 List expected{parent};for(int i=1;i<=4000;++i)expected.push_back(parent+"/c"+to_string(i));
 auto writeRaw=[&](const string&f,const string&raw){std::ofstream out(f,std::ios::binary|std::ios::trunc);out.write(raw.data(),raw.size());out.close();check(bool(out),"write catalog fixture");};
 const string valid=serializeList15(expected);
 writeRaw(file,valid);
 bool complete=false;auto index=load(key,&complete);
 std::fprintf(stderr,"chapter_catalog_size=%zu complete=%d\n",index.size(),(int)complete);
 check(index==expected&&complete,"all 4000 cached chapters with exact order");
 // A local downloaded chapter near the tail must bind the full cached
 // navigation grid, rather than fall back to a network lookup.
 const int last=3901;const string target=filename(parent,expected[last]);
 check(save("ref"+idof(target),{parent,expected[last]}),"exact local ref");
 bind15(target);
 check(passage15().enabled&&legacyParent15.empty()&&session.parent==parent&&session.pos==last-1&&
       session.chapters.size()==4000&&session.chapters.back()==expected.back(),"late local chapter restores full grid");
 resetRuntime();
 session.parent=parent;session.chapters={expected[last]};session.pos=0;session.single=true;session.returnHome=true;
 manga_reader::options().returning=100;
 restoreResumeGrid("");
 check(!session.single&&!session.returnHome&&session.pos==last-1&&session.chapters.size()==4000&&
       session.chapters.back()==expected.back(),"late resume restores full grid without network");
 manga_reader::options().returning=0;resetRuntime();
 auto readBad=[&](const string&raw){writeRaw(file,raw);complete=true;check(load(key,&complete).empty()&&!complete,"reject damaged catalog");check(readFile(file)==raw,"reconstructible bad cache untouched");};
 readBad(valid.substr(0,valid.size()-1));
 readBad(valid+"https://mangakatana.com/manga/chapter-catalog.999/c4001\n");
 readBad(parent+"\n"+string(700,'a')+"\n"+expected[1]+"\n");
 readBad(parent+"\ninvalid\n"+expected[1]+"\n");
 readBad(K+"/manga/other.123\n"+expected[1]+"\n");
 string embedded=parent+"\n"+expected[1];embedded.push_back('\0');embedded+="abc\n";
 readBad(embedded);
 writeRaw(file,valid);network_buffer_guard::TestAvailableBytes().store(1024);
 complete=true;check(load(key,&complete).empty()&&!complete,"low-heap cache declined");
 network_buffer_guard::TestAvailableBytes().store(std::numeric_limits<uint64_t>::max());
 check(load(key,&complete)==expected&&complete,"cache retry succeeds after heap recovery");
 writeRaw(file+".old",valid);check(remove(file.c_str())==0,"missing primary fixture");
 complete=true;check(load(key,&complete)==expected&&!complete,"missing primary uses full valid backup");
 puts("PASS catalog 4000 entries, late local binding, six corrupt records, low-heap retry and missing-primary backup");
}

void testStartupRefReadBudget(){
 resetRuntime();List history;
 const size_t count=600;const string missing="Deleted history.cbz",missingUrl=K+"/manga/deleted.999";
 for(size_t i=1;i<=count;++i){
  const string u=K+"/manga/refscan-"+to_string(i)+"."+to_string(i),c=u+"/c2",f=filename(u,c),key="ref"+idof(f);
  check(writeSyncedText(paths::GetBookDir()+"/"+f,"CBZ fixture"),"local file fixture");
  if(i==1){
   check(writeSyncedText(path(key),"invalid ref\n")&&writeSyncedText(path(key)+".old",serializeList15({u,c})),"corrupt primary with valid backup");
  }else check(writeSyncedText(path(key),serializeList15({u,c})),"valid ref");
  if(i<=100)history.push_back(f);
 }
 history.push_back(missing);
 check(writeSyncedText(path("ref"+idof(missing)),serializeList15({missingUrl}))&&writeSyncedText(path("history"),serializeList15(history)),"missing-file history ref");
 libraryReady=false;libraryUnified=uid::Library();owners.clear();memo04.clear();unifiedAlternates.clear();
 testPrimaryRefReads15=0;initUnifiedLibrary();
 check(libraryReady&&libraryReport.downloads==(int)count&&libraryReport.history==101,"all 600 downloads and 101 history references retained");
 check(testPrimaryRefReads15==602,"each local ref once; missing history ref still recovered in both required phases");
 for(size_t i=1;i<=count;++i){
  const string u=K+"/manga/refscan-"+to_string(i)+"."+to_string(i),c=u+"/c2",f=filename(u,c);
  bool found=false;for(const auto&kv:libraryUnified.works)for(const auto&r:kv.second.refs)if(r.url==u)
   for(size_t j=0;j<kv.second.downloads.size();++j)if(kv.second.downloads[j]==f&&kv.second.downloadUrls[j]==c)found=true;
  check(found,"exact ref owner and chapter");
 }
 const string canonical=K+"/manga/refscan-1.1",ref=path("ref"+idof(filename(canonical,canonical+"/c2")));
 check(fileMatchesText(ref,serializeList15({canonical,canonical+"/c2"}))&&fileMatchesText(ref+".old",serializeList15({canonical,canonical+"/c2"}))&&fileMatchesText(ref+".corrupt","invalid ref\n"),"recovered primary exact");
 const string fixed=uid::SerializeLibrary(libraryUnified);const size_t now=testPrimaryRefReads15;
 check(writeSyncedText(ref,"invalid ref\n"),"restore same primary corruption");
 // Previous production scanner, instrumented by the same guarded reader;
 // restore input and fresh process state, then compare actual read attempts.
 libraryReady=false;libraryUnified=uid::Library();owners.clear();memo04.clear();unifiedAlternates.clear();
 testPrimaryRefReads15=0;initUnifiedLibraryBeforeRefscan();
 check(libraryReady&&uid::SerializeLibrary(libraryUnified)==fixed,"old scanner identical data");
 check(testPrimaryRefReads15>now,"previous scanner actually reread local refs");
 printf("REFSCAN baseline=%zu current=%zu\n",testPrimaryRefReads15,now);
}
void testPageMarkerGuard(){
 resetRuntime();
 const string f="marker-guard.cbz",key="page"+idof(f),file=path(key),old=file+".old";
 const string legacy=f+"\n1\n4\n",good=f+"\n2\n4\n123456\n";
 auto resetMemo=[&](){memo04.erase(key);};
 check(writeSyncedText(file,legacy),"legacy marker");
 resetMemo();check(readProgress(f).page==1&&readProgress(f).count==4,"legacy strict marker accepted");
 const string malformed=f+"\nNaN\n4\n-1\n";
 check(writeSyncedText(file,malformed)&&writeSyncedText(old,good),"malformed primary and valid backup");
 resetMemo();check(readProgress(f).page==2&&pageFileStamp(f)==123456,"valid backup recovered, invalid number and negative stamp rejected");
 check(fileMatchesText(file,good)&&fileMatchesText(old,good)&&fileMatchesText(file+".corrupt",malformed),"corrupt primary preserved and good backup not rotated");
 check(save(key,{f,"3","4","123457"})&&readProgress(f).page==3&&fileMatchesText(old,good),"next durable page update preserves validated prior backup");
 for(const auto&bad:List{f+"\n0x1\n4\n",f+"\n2junk\n4\n",f+"\n2\n4\n18446744073709551615\n",f+"\n2\n4\n-1\n",f+"\n2\n4\n5\nextra\n"}){
  List rows;check(!parsePageText15(bad,key,rows),"strict malformed marker rejected");
 }
 check(writeSyncedText(file,string(8192,'x')),"oversized marker fixture");
 resetMemo();check(readProgress(f).page<0&&!save(key,{f,"0","4","123458"})&&fileMatchesText(file,string(8192,'x'))&&fileMatchesText(old,good),"oversized primary not read or overwritten, backup retained");
 check(writeSyncedText(file,malformed),"corrupt primary fixture again");
 for(int n=1;n<=10;++n)check(writeSyncedText(file+".corrupt"+(n==1?string():"."+to_string(n)),"older-corruption"),"fill preservation slots");
 resetMemo();check(readProgress(f).page==2&&!save(key,{f,"0","4","123458"})&&fileMatchesText(file,malformed)&&fileMatchesText(old,good),"read-only validated backup when preservation blocked");
 remove((file+".corrupt.10").c_str());resetMemo();
 check(readProgress(f).page==2&&fileMatchesText(file,good)&&fileMatchesText(file+".corrupt.10",malformed),"recovery after preservation becomes possible");
 // Deferred executor uses the same strict write and backup protection.
 const string malformed2=f+"\n0junk\n4\n123456\n";
 check(writeSyncedText(file,malformed2),"new corrupt primary");
 remove((file+".corrupt.9").c_str());resetMemo();
 manga_persist::Job j;j.hasBookmark=true;j.bookmark.path=file;j.bookmark.text=f+"\n1\n4\n123459\n";
 const auto n=persistWriter15().submitReturn(std::move(j));std::vector<manga_persist::Result> results;persistWriter15().drainReturn(results);
 check(results.size()==1&&results[0].id==n&&results[0].ok0&&fileMatchesText(old,good)&&fileMatchesText(file+".corrupt.9",malformed2),"worker preserves corrupt primary and exact backup");
 resetMemo();check(readProgress(f).page==1,"worker marker read exact");
}
void testShutdownDisplayedProgress(){
 resetRuntime();const string parent=K+"/manga/shutdown-fixture.555",c1=parent+"/c1",c2=parent+"/c2";
 session.parent=parent;session.chapters={c1,c2};session.pos=0;
 const string first=filename(parent,c1),second="Online - "+filename(parent,c2);
 check(save("page"+idof(first),{first,"0","4","123"}),"seed local marker");
 auto& opt=manga_reader::options();opt.returning=100;
 auto& p=shown12();p.file=first;p.shown(first.c_str(),1,4,true);p.shown(first.c_str(),3,4,false);
 MangaStop15();
 check(readProgress(first).page==1&&lookupShared(parent,c1).rec.page==1&&!opt.saveMark,"direct shutdown persists valid page without waiting for menu paint");
 p=Progress12();p.file=first;p.shown(first.c_str(),2,4,false);
 MangaStop15();check(readProgress(first).page==1,"shutdown without valid display preserves prior marker");

 // A valid newly opened online chapter may have rendered before the first
 // MangaTick. Commit its resume mapping during the final controlled shutdown.
 session.pos=1;passage15().from=-1;
 check(save("resume"+idof(parent),{parent,filename(parent,c1),c1}),"seed previous online resume");
 staged21={parent,filename(parent,c2),c2};
 p=Progress12();p.file=second;p.shown(second.c_str(),2,4,true);
 MangaStop15();check(readProgress(second).page==2&&lookupShared(parent,c2).rec.page==2
     &&load("resume"+idof(parent))[2]==c2&&staged21.empty(),"shutdown commits valid newly presented online chapter");

 // Menu return created a pending callback but OS close occurred before
 // paint. Save the bookmark while leaving the UI-specific callback unused.
 p=Progress12();p.file=second;p.shown(second.c_str(),3,4,true);
 persistDisplayed15(p,false);check(opt.saveMark&&pendingKey05=="page"+idof(second),"deferred menu mark waiting");
 p=Progress12();opt.afterPaint=[](){std::abort();};
 MangaStop15();check(!opt.saveMark&&!opt.afterPaint&&pendingKey05.empty()&&readProgress(second).page==3
     &&lookupShared(parent,c2).rec.page==3,"unpainted return is drained at shutdown without UI callback");

 // A real failed write cannot replace the last valid SD data or report clean
 // logical progress. If SD access is restored, the retained revision retries.
 const string before=readFile(progressPath()),tmp=progressPath()+".new";
 check(mkdir(tmp.c_str(),0700)==0&&writeSyncedText(tmp+"/blocked","x"),"block progress storage");
 p=Progress12();p.file=second;p.shown(second.c_str(),0,4,true);
 const auto draws=display_calls;
 MangaStop15();
 check(readProgress(second).page==0&&fileMatchesText(progressPath(),before)&&sharedProgDirty15()
       &&display_calls==draws,"shutdown failure preserves prior logical data and local mark without prompting");
 check(remove((tmp+"/blocked").c_str())==0&&rmdir(tmp.c_str())==0,"restore SD access");
 MangaStop15();
 check(!sharedProgDirty15()&&lookupShared(parent,c2).rec.page==0&&fileMatchesText(progressPath(),prog::Serialize(sharedProgCache)),"subsequent controlled shutdown retries pending data");

 // Resume's atomic rename can fail independently of the page and logical
 // files; never show a modal dialog after APT close.
 session.pos=0;const string virtualFirst="Online - "+filename(parent,c1);
 const string resumePath=path("resume"+idof(parent)),resumeTmp=resumePath+".new",oldResume=readFile(resumePath);
 check(mkdir(resumeTmp.c_str(),0700)==0&&writeSyncedText(resumeTmp+"/blocked","x"),"block resume only");
 staged21={parent,filename(parent,c1),c1};p=Progress12();p.file=virtualFirst;p.shown(virtualFirst.c_str(),2,4,true);
 const auto beforeResumeDraws=display_calls;
 MangaStop15();
 check(fileMatchesText(resumePath,oldResume)&&readProgress(virtualFirst).page==2&&lookupShared(parent,c1).rec.page==2
    &&display_calls==beforeResumeDraws,"blocked resume retains old mapping; current page and logical mark survive, no modal");
 check(remove((resumeTmp+"/blocked").c_str())==0&&rmdir(resumeTmp.c_str())==0,"restore resume fixture");
 opt.returning=0;p=Progress12();
}
void testDisplayedChapterIdentity(){
 resetRuntime();const string parent=K+"/manga/chapter-identity.321",c1=parent+"/c1",c2=parent+"/c2";
 session.parent=parent;session.chapters={c1,c2};session.pos=1;passage15().from=0;
 const string local1=filename(parent,c1),online2="Online - "+filename(parent,c2);
 Progress12 one;one.file=local1;one.shown(local1.c_str(),1,4,true);
 persistDisplayed15(one,true);
 auto a=lookupShared(parent,c1),b=lookupShared(parent,c2);
 check(a.found&&a.rec.page==1&&!b.found,"outgoing local chapter owns its progress instead of destination");
 check(readProgress(local1).page==1,"outgoing local marker exact");
 session.pos=0;passage15().from=1;
 Progress12 two;two.file=online2;two.shown(online2.c_str(),3,4,true);
 persistDisplayed15(two,true);
 a=lookupShared(parent,c1);b=lookupShared(parent,c2);
 check(a.found&&a.rec.page==1&&b.found&&b.rec.page==3,"outgoing virtual chapter persisted independently on reverse transition");
 const string unrelated="Unrelated fixture.cbz";
 Progress12 free;free.file=unrelated;free.shown(unrelated.c_str(),2,4,true);
 persistDisplayed15(free,true);
 check(readProgress(unrelated).page==2&&lookupShared(parent,c1).rec.page==1&&lookupShared(parent,c2).rec.page==3,"unrelated CBZ keeps local mark without changing stale session");
 const string other=K+"/manga/other-identity.222",oc=other+"/c1",localOther=filename(other,oc);
 check(save("ref"+idof(localOther),{other,oc}),"exact local ref fixture");
 Progress12 direct;direct.file=localOther;direct.shown(localOther.c_str(),2,5,true);
 persistDisplayed15(direct,true);
 check(lookupShared(other,oc).found&&lookupShared(other,oc).rec.page==2,"local ref resolves independently of old session");
 const string wrong="Wrong fixture.cbz";
 check(!save("ref"+idof(wrong),{other,c1}),"mismatched provider work write rejected");
 check(writeSyncedText(path("ref"+idof(wrong)),serializeList15({other,c1})),"mismatched provider work corruption fixture");
 Progress12 bad;bad.file=wrong;bad.shown(wrong.c_str(),0,1,true);persistDisplayed15(bad,true);
 check(readProgress(wrong).page==0&&lookupShared(other,oc).rec.page==2,"mismatched chapter reference cannot create shared progress");
 const string legacy="old-custom-name.cbz";
 check(save("ref"+idof(legacy),{other,oc}),"legacy renamed ref fixture");
 Progress12 old;old.file=legacy;old.shown(legacy.c_str(),4,5,true);persistDisplayed15(old,true);
 check(lookupShared(other,oc).rec.page==2,"unconfirmed renamed ref is insufficient");
 libraryReady=true;uid::Work w;uid::Ref ref;ref.url=other;ref.provider='K';w.refs.push_back(ref);w.downloads={legacy};w.downloadUrls={oc};libraryUnified.works["fixture"]=w;
 persistDisplayed15(old,true);
 check(lookupShared(other,oc).rec.page==4,"exact corroborated legacy download ref preserves shared progress");
 const vector<pair<string,string>> providers={
  {K+"/manga/fixture.321",K+"/manga/fixture.321/c1"},
  {P+"/manga/123/fixture",P+"/chapters/123-10010000/fixture-chapter-1"},
  {L+"/manga/ABCDEF/fixture",L+"/leer/ABCDEF/fixture/1"},
  {I+"/ver/manga/fixture/5cc13fca-2e10-41e7-bbca-d70353d6a55a",I+"/ver/manga/fixture/5cc13fca-2e10-41e7-bbca-d70353d6a55a/1cc13fca-2e10-41e7-bbca-d70353d6a55a"},
  {RSITE+"/titles/fixture",RSITE+"/manga/fixture/1-101"},
  {MSITE+"/manga/fixture",MSITE+"/manga/fixture/1-1"}};
 for(const auto&v:providers){
  string u,c;session.parent=v.first;session.chapters={v.second};session.pos=0;passage15().from=-1;
  const string name=filename(v.first,v.second);
  check(displayedChapter15("Online - "+name,u,c)&&u==v.first&&c==v.second,"all six provider virtual identities");
  check(save("ref"+idof(name),{v.first,v.second}),"six provider local refs stored");
  session=Session();
  check(displayedChapter15(name,u,c)&&u==v.first&&c==v.second,"all six provider local reference identities");
 }
}
void testPresentedProgress(){
 resetRuntime();const string parent=K+"/manga/displayed-fixture.222",chapter=parent+"/c1";
 session.parent=parent;session.chapters={chapter};session.pos=0;
 const string file="Online - "+filename(parent,chapter),key="page"+idof(file);
 check(save(key,{file,"2","4","123"}),"seed existing marker");
 auto& p=shown12();p.file=file;p.shown(file.c_str(),0,4,false);
 persistDisplayed15(p,true);
 check(readProgress(file).page==2&&!p.hasPresented(),"no valid image preserves existing marker");
 p.shown(file.c_str(),1,4,true);p.shown(file.c_str(),3,4,false);
 check(p.page==3&&p.presentedPage==1,"failed page remains navigable but not persistent");
 Passage15 edge;edge.enabled=true;edge.request(1,3,4,p.page);
 check(edge.edge==1&&p.presentedPage==1,"displayed error endpoint allows chapter advance without saving invalid image");

 persistDisplayed15(p,true);check(readProgress(file).page==1,"return saves last valid image");
 p.shown(file.c_str(),0,5,false);persistDisplayed15(p,true);
 check(readProgress(file).page==1&&!p.hasPresented(),"changed count cannot persist stale displayed page");
 p.shown(file.c_str(),4,5,true);persistDisplayed15(p,true);
 check(readProgress(file).page==4&&readProgress(file).count==5,"valid new count saves");
 legacyWebpResume().begin(file,5);p.shown(file.c_str(),2,5,true);persistDisplayed15(p,true);
 check(readProgress(file).page==4,"legacy remap remains guarded before explicit navigation");
 legacyWebpResume().navigated(file.c_str(),2,3,5);p.shown(file.c_str(),3,5,false);persistDisplayed15(p,true);
 check(readProgress(file).page==4,"failed legacy target cannot replace marker");
 p.shown(file.c_str(),3,5,true);persistDisplayed15(p,true);
 check(readProgress(file).page==3,"valid navigated legacy target saves");
 legacyWebpResume().clear();
}
void testProgressRetry15(){
 resetRuntime();unifiedAlternates.clear();
 const string file=progressPath(),tmp=file+".new",sentinel=tmp+"/blocked";
 auto block=[&](){check(mkdir(tmp.c_str(),0700)==0&&writeSyncedText(sentinel,"blocked"),"nonempty blocked write target");};
 auto unblock=[&](){check(remove(sentinel.c_str())==0&&rmdir(tmp.c_str())==0,"write target reopened");};
 const string parent=K+"/manga/retry-fixture.111",chapter=parent+"/c1";
 check(recordLogical(parent,chapter,1,10,"return"),"initial progress persisted");
 const string original=readFile(file);
 block();check(!recordLogical(parent,chapter,2,10,"return")&&sharedProgDirty15(),"failed direct write leaves dirty revision");
 const auto stamp=sharedProgCache.front().stamp;
 check(!recordLogical(parent,chapter,2,10,"return")&&sharedProgDirty15()&&fileMatchesText(file,original),"unchanged command must not falsely report persisted");
 unblock();check(recordLogical(parent,chapter,2,10,"return")&&!sharedProgDirty15()&&sharedProgCache.front().stamp==stamp,"identical retry persists original stamp");
 check(fileMatchesText(file,prog::Serialize(sharedProgCache)),"direct retry exact");

 const string a=K+"/manga/migrate-retry-a.123",b=P+"/manga/123/migrate-retry-b";
 const string ka=workIdentityKey(a),kb=workIdentityKey(b);check(ka!=kb,"distinct migration identities");
 prog::Record rec;rec.workKey=max(ka,kb);rec.chapterUrl=a+"/c1";rec.provider='K';rec.file="Online-fixture.cbz";rec.page=3;rec.count=10;rec.stamp=123456;rec.evidence="fixture";
 const string beforeMigration=prog::Serialize({rec});
 check(writeSyncedText(file,beforeMigration),"migration fixture");sharedProgLoaded=false;sharedProgRetryAt=0;check(loadSharedProgress(),"migration loaded");
 unifiedAlternates[a]=b;unifiedAlternates[b]=a;
 block();reconcileProgressKeys();check(sharedProgDirty15()&&sharedProgCache.front().workKey==min(ka,kb)&&fileMatchesText(file,beforeMigration),"migration failed on SD but remains in RAM");
 unblock();sharedProgSaveRetryAt=0;reconcileProgressKeys();
 check(!sharedProgDirty15()&&fileMatchesText(file,prog::Serialize(sharedProgCache))&&sharedProgCache.front().stamp==rec.stamp,"moved==0 still retries dirty migration");

 auto deferred=[&](int page){
  pendingKey05="page-retry-fixture";pendingMark05={"local-fixture.cbz",to_string(page),"10","123"};
  pendingLogParent21=parent;pendingLogChapter21=chapter;pendingLogPage21=page;pendingLogCount21=10;
  deferReturnPersist15();
 };
 const string beforeDeferred=readFile(file);
 block();deferred(4);persistDrainReturnMain();
 check(sharedProgDirty15()&&fileMatchesText(file,beforeDeferred)&&load("page-retry-fixture").size()==4,"worker failure retains dirty progress and legacy marker");
 unblock();deferred(4);persistDrainReturnMain();
 check(!sharedProgDirty15()&&fileMatchesText(file,prog::Serialize(sharedProgCache)),"unchanged deferred return retries");
 deferred(5);
 check(recordLogical(parent,chapter,6,10,"return")&&!sharedProgDirty15()&&fileMatchesText(file,prog::Serialize(sharedProgCache)),"newer revision survives stale worker result");
 auto lookup=lookupShared(parent,chapter);check(lookup.found&&lookup.rec.page==6,"latest page persisted");
 block();check(!recordLogical(parent,chapter,7,10,"return")&&sharedProgDirty15(),"failure before shutdown");
 unblock();persistShutdownMain();check(!sharedProgDirty15()&&fileMatchesText(file,prog::Serialize(sharedProgCache)),"shutdown retries pending progress");
 check(lookupShared(parent,chapter).rec.page==7,"last page retained");
 unifiedAlternates.clear();
}
void testAlternateReadGuard03(){
 resetRuntime();
 const string a=K+"/manga/fixture-one.111",b=P+"/manga/123/fixture-one";
 const string c=K+"/manga/fixture-two.222",d=P+"/manga/234/fixture-two";
 check(suni::CompatiblePair(a,b)&&suni::CompatiblePair(c,d),"compatible fixture pairs");
 const string file=path("altPairs"),old=file+".old",good=a+"\t"+b+"\n";
 const string malformed=good+string(200000,'x')+"\t"+d+"\n";
 check(writeSyncedText(file,malformed)&&writeSyncedText(old,good),"malformed alternate fixture");
 auto snap=readAlternateSnapshot03();
 check(snap.primary&&snap.writable&&snap.rows.size()==1&&fileMatchesText(file,good)&&fileMatchesText(old,good)&&fileMatchesText(file+".corrupt",malformed),"verified backup restored and original preserved");
 unifiedAlternates.clear();loadSavedAlternates();
 check(unifiedAlternates[a]==b&&unifiedAlternates[b]==a,"restored association loaded");
 unifiedAlternates[c]=d;unifiedAlternates[d]=c;persistAlternates();
 const string updated=good+c+"\t"+d+"\n";
 check(fileMatchesText(file,updated)&&fileMatchesText(old,good)&&fileMatchesText(file+".corrupt",malformed),"additional association writes without damaging backup");
 remove(file.c_str());
 snap=readAlternateSnapshot03();
 check(snap.primary&&snap.writable&&fileMatchesText(file,good)&&fileMatchesText(old,good),"missing primary restored");
 const string oversized(kAltPairFileCap03+1,'z');
 check(writeSyncedText(file,oversized),"oversized fixture");persistAlternates();
 check(fileMatchesText(file,oversized)&&fileMatchesText(old,good),"oversized primary never rotates over backup");
 check(writeSyncedText(file,malformed),"blocked fixture");check(mkdir((file+".restore.new").c_str(),0700)==0,"blocked restore directory");persistAlternates();
 check(fileMatchesText(file,malformed)&&fileMatchesText(old,good),"blocked restore leaves both unchanged");
 rmdir((file+".restore.new").c_str());remove(old.c_str());
 snap=readAlternateSnapshot03();
 check(!snap.writable&&snap.rows.size()==1&&snap.rows.front()==a+"\t"+b,"salvage valid rows with no backup, no writes");
 persistAlternates();check(fileMatchesText(file,malformed),"no backup means original retained");
 const string legacy=a+"\t"+b+"\r\n"+c+"\t"+d;
 check(writeSyncedText(file,legacy),"CRLF and no trailing newline fixture");
 snap=readAlternateSnapshot03();check(snap.primary&&snap.writable&&snap.rows.size()==2&&snap.raw==legacy,"legacy line endings accepted");
 auto &available=network_buffer_guard::TestAvailableBytes();available.store(network_buffer_guard::kSpareHeapBytes);
 persistAlternates();check(fileMatchesText(file,legacy)&&metadataMissing15(old),"low heap cannot overwrite primary");
 available.store(UINT64_MAX);snap=readAlternateSnapshot03();check(snap.primary&&snap.writable&&snap.rows.size()==2,"heap returned; retry successful");
 unifiedAlternates.clear();
}

void testAlternateBatch03(){
 resetRuntime();unifiedAlternates.clear();
 const string file=path("altPairs");
 const string a=K+"/manga/existing-pair.654",b=P+"/manga/654/existing-pair";
 const string initial=a+"\t"+b+"\n";
 check(writeSyncedText(file,initial),"initial association fixture");
 loadSavedAlternates();
 List raw;map<string,string> alts;
 for(int n=1;n<=100;++n){
  const string slug="batch-pair-"+to_string(n);
  raw.push_back(K+"/manga/"+slug+"."+to_string(n));
  raw.push_back(P+"/manga/"+to_string(n)+"/"+slug);
 }
 const List grouped=groupReliable(raw,alts);
 check(grouped.size()==100&&alts.size()==200,"all 100 pairs grouped in live view");
 const auto snap=readAlternateSnapshot03();
 check(snap.primary&&snap.writable&&snap.rows.size()==101&&fileMatchesText(file+".old",initial),"single durable write preserves exact pre-batch backup");
 for(size_t n=0;n<raw.size();n+=2)check(unifiedAlternates[raw[n]]==raw[n+1]&&unifiedAlternates[raw[n+1]]==raw[n],"live associations exact");
 const string c=K+"/manga/progress-test-a.771",d=P+"/manga/771/progress-test-b";
 const string k1=workIdentityKey(c),k2=workIdentityKey(d);check(k1!=k2,"distinct work keys for migration");
 prog::Record rec;rec.workKey=max(k1,k2);rec.chapterUrl=c+"/c1";rec.provider='K';rec.file="Online-fixture.cbz";rec.page=3;rec.count=8;rec.stamp=12345;rec.evidence="fixture";
 check(writeSyncedText(progressPath(),prog::Serialize({rec})),"progress fixture");
 sharedProgLoaded=false;sharedProgRetryAt=0;check(loadSharedProgress(),"load progress fixture");
 const string prior=readFile(file);
 {
  AlternateBatch03 batch;
  rememberAlternate(c,d);
  check(fileMatchesText(file,prior),"disjoint association deferred until batch end");
 }
 check(sharedProgCache.size()==1&&sharedProgCache.front().workKey==min(k1,k2)&&sharedProgCache.front().page==3,"batch migrates progress without loss");
 check(fileMatchesText(file+".old",prior)&&readAlternateSnapshot03().rows.size()==102,"batch persists then migrates");
 unifiedAlternates.clear();
}
void testLibraryReadGuard15(){
 resetRuntime();SdLibraryFs fs;uid::Library authoritative,stale;
 uid::Work a;a.id="W-one";a.lang=locale::Lang::En;a.canonicalTitle="One";a.normKey="one";a.refs.push_back(uid::Ref{'K',"https://mangakatana.com/manga/fixture-one.111","fixture-one","One",""});
 uid::Work b=a;b.id="W-two";b.canonicalTitle="Two";b.refs.front().url="https://mangakatana.com/manga/fixture-two.222";b.refs.front().slug="fixture-two";
 authoritative.works[a.id]=a;authoritative.works[b.id]=b;stale.works[a.id]=a;
 const string good=uid::SerializeLibrary(authoritative),old=uid::SerializeLibrary(stale),file=path("libraryV2"),backup=path("libraryV2.old");
 check(writeSyncedText(file,good)&&writeSyncedText(backup,old),"library primary and stale backup fixtures");
 auto&available=network_buffer_guard::TestAvailableBytes();available.store(network_buffer_guard::kSpareHeapBytes);uid::Library lib;mig::Report report;mig::LegacyInputs inputs;
 check(!mig::LoadOrMigrate(fs,inputs,lib,report)&&!report.writable,"unreadable library not treated as missing");
 check(!mig::SaveLibrary(fs,stale)&&fileMatchesText(file,good)&&fileMatchesText(backup,old),"low heap save refuses to overwrite authoritative data");
 available.store(UINT64_MAX);check(mig::LoadOrMigrate(fs,inputs,lib,report)&&report.writable&&lib.works.size()==2,"retry loads authoritative library");
 const string corrupt="M3LIB\t2\n"+string(512*1024,'\t')+"\n";
 check(writeSyncedText(backup,good)&&writeSyncedText(file,corrupt),"delimiter-heavy library damage fixture");
 for(int n=1;n<=10;++n)check(writeSyncedText(file+".corrupt"+(n==1?string():"."+to_string(n)),"older-damage"),"occupied corruption slot");
 check(mig::LoadOrMigrate(fs,inputs,lib,report)&&!report.writable&&lib.works.size()==2,"read-only backup when damage cannot be preserved");
 check(fileMatchesText(file,corrupt)&&fileMatchesText(backup,good),"unpreserved damage and backup untouched");
 remove((file+".corrupt.10").c_str());check(mkdir((file+".restore.new").c_str(),0700)==0,"blocked restore fixture");
 check(mig::LoadOrMigrate(fs,inputs,lib,report)&&!report.writable&&fileMatchesText(file,corrupt)&&fileMatchesText(backup,good),"blocked restore keeps valid backup and exact old primary");
 rmdir((file+".restore.new").c_str());
 check(mig::LoadOrMigrate(fs,inputs,lib,report)&&report.writable&&lib.works.size()==2&&fileMatchesText(file,good)&&fileMatchesText(backup,good)&&fileMatchesText(file+".corrupt.10",corrupt),"validated backup restores without rotating damaged primary over backup");
 check(mkdir((file+".old.new").c_str(),0700)==0,"blocked backup-copy fixture");
 check(!mig::SaveLibrary(fs,stale)&&fileMatchesText(file,good)&&fileMatchesText(backup,good),"native verified replace refuses failed backup without changing either file");
 rmdir((file+".old.new").c_str());
 check(mig::SaveLibrary(fs,stale)&&fileMatchesText(file,old)&&fileMatchesText(backup,good),"ordinary later save retains previous valid library");
}

void testMemoryPressureAndCovers() {
  resetRuntime();
  {CoverRetry12 retry;Loader loader(retry);loader.data.assign(policy::kMaxCoverBytes,'x');
   check(loader.data.capacity()>=policy::kMaxCoverBytes,"reuse buffer fixture");
   loader.clear();check(loader.data.empty()&&loader.data.capacity()<4096,"explicit cover clear releases compressed buffer");}
  audit19::begin("memory");
  image_memory::Bytes buffer;
  check(buffer.resize(4), "small buffer allocate");
  check(!buffer.resize(8u * 1024u * 1024u + 1), "image buffer budget enforced");
  check(buffer.size() == 4, "rejected resize preserves old buffer");
  audit19::finish(0);
  std::string memoryLog = logText("r07_memory.log");
  check(memoryLog.find("alloc_fail") != std::string::npos &&
            memoryLog.find("where=image_buffer_limit") != std::string::npos,
        "allocation failure telemetry");

  // Prime more pages than the 12-page RAM cache permits.
  resetRuntime();
  const std::string chap = chapterUrl("mem-one");
  List urls;
  for (int i = 1; i <= 14; ++i) urls.push_back(imageUrl("mem-one", i));
  manga_online::Prepare("Online - mem.cbz", chap, urls);
  const std::string jpeg = readFile(gJpegPath);
  check(!jpeg.empty(), "test jpeg readable");
  for (int i = 0; i < 14; ++i)
    check(manga_online::Prime15(chap, urls[i], jpeg) == (i < 12),
          "cache page cap evicts/rejects beyond 12 pages");
  std::string httpLog = logText("r07_http.log");
  check(httpLog.find("result=prime_rejected") != std::string::npos &&
            httpLog.find("reason=pages") != std::string::npos,
        "cache page rejection telemetry");
  CbzPageEntry e;
  e.path = urls[0];
  e.normalized_path = chap;
  std::vector<unsigned char> bytes;
  check(manga_online::Read(e, &bytes, format_limits::kMaxCbzPageEntryBytes) &&
            bytes == std::vector<unsigned char>(jpeg.begin(), jpeg.end()),
        "primed cached page readable without network");

  // Budget pressure: four 3 MiB valid-header images fill 12 MiB; the fifth is
  // rejected by the byte budget even below the page cap.
  resetRuntime();
  const std::string chapBig = chapterUrl("mem-big");
  List urlsBig;
  for (int i = 1; i <= 6; ++i)
    urlsBig.push_back(imageUrl("mem-big", i));
  manga_online::Prepare("Online - mem-big.cbz", chapBig, urlsBig);
  const size_t targetSize = 3u * 1024u * 1024u;
  std::string big = largeCompleteJpeg(jpeg,targetSize);
  check(big.size()==targetSize && m3::imageCompleteBytes((const unsigned char*)big.data(),big.size()), "exact-size complete JPEG fixture");
  for (int i = 0; i < 6; ++i) {
    bool accepted=manga_online::Prime15(chapBig, urlsBig[i], big);
    if(accepted != (i < 4)) std::fprintf(stderr,"cache budget i=%d accepted=%d size=%zu capacity=%zu\n%s\n",i,int(accepted),big.size(),big.capacity(),logText("r07_http.log").c_str());
    check(accepted == (i < 4), "cache byte budget rejects pages over 12 MiB");
  }
  httpLog = logText("r07_http.log");
  check(httpLog.find("reason=budget") != std::string::npos,
        "cache byte budget rejection telemetry");

  // Covers: real HTTPS fetch, worker decode, writer thread and failure log.
  resetRuntime();
  const std::string coverKey = seriesUrl("cover-series");
  images[coverKey] = imageUrl("cover-good", 1);
  visible = {coverKey};
  int freeBefore = hostFreeCount, joinBefore = hostJoinCount;
  {
    Network net;
    Covers12 covers;
    for (int i = 0; i < 300 && artFor(coverKey).empty(); ++i) {
      covers.tick(net, false, false);
      std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    check(artFor(coverKey).size() == policy::kThumbBytes,
          "cover fetched and decoded");
    for (int i = 0; i < 20; ++i) {
      covers.tick(net, false, false);
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    covers.clear();
  }
  check(hostFreeCount > freeBefore && hostJoinCount > joinBefore,
        "cover worker and writer threads released");
  std::string coversLog = logText("r07_covers.log");
  check(coversLog.find("cover_metric") != std::string::npos &&
            coversLog.find("event=http") != std::string::npos &&
            coversLog.find("event=decode") != std::string::npos,
        "cover timing telemetry");

  // Malformed cover logs cover_decode and releases resources cleanly.
  resetRuntime();
  const std::string badCover = seriesUrl("bad-cover-series");
  images[badCover] = imageUrl("bad-cover", 1);
  visible = {badCover};
  {
    Network net;
    Covers12 covers;
    for (int i = 0; i < 150 && !countLines(logText("r07_covers.log"),
                                           "cover_decode"); ++i) {
      covers.tick(net, false, false);
      std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    covers.clear();
  }
  coversLog = logText("r07_covers.log");
  check(coversLog.find("cover_decode") != std::string::npos &&
            coversLog.find("signature=") != std::string::npos,
        "cover decode failure telemetry");
}

void testReopenWrite() {
  const std::string parent = seriesUrl("reopen-series");
  const std::string chap = chapterUrl("reopen-one");
  const std::string online = saveProgress(parent, chap, 2, 4);
  resetRuntime();
  configureDirect(parent, {chap}, 0);
  const std::string target = openSessionDirect("grid");
  check(target == "manga-online:/" + online, "reopen write target");
  check(readAndDraw(target, 2), "reopen write read saved page");
  MangaStop15();
  check(statCount("/chapter/reopen-one") == 1, "reopen write index once");
  check(statCount("/img/reopen-one/p3.jpg") == 1,
        "reopen write image once");
}

void testReopenRead() {
  const std::string parent = seriesUrl("reopen-series");
  const std::string chap = chapterUrl("reopen-one");
  const std::string online = "Online - " + filename(parent, chap);
  resetRuntime();
  const Progress12 saved = readProgress(online);
  check(saved.page == 2 && saved.count == 4,
        "saved page persisted across process restart");
  configureDirect(parent, {chap}, 0);
  const std::string target = openSessionDirect("grid");
  check(target == "manga-online:/" + online, "reopen read target");
  check(readAndDraw(target, 2), "reopen read restored page 2");
  const std::string openLog = logText("r07.log");
  check(countLines(openLog, "stage=requested_page page=2") >= 2,
        "both app runs requested saved page 2");
  check(countLines(openLog, "stage=draw page=2") >= 2,
        "both app runs drew page 2");
  MangaStop15();
}

std::string findPageIndexFile() {
  DIR *d = opendir(pageIndexDirectory05().c_str());
  if (!d) return "";
  std::string found;
  while (auto e = readdir(d)) {
    std::string n = e->d_name;
    if (n.compare(0,8,"pageurls") == 0 && n.find(".new") == std::string::npos) {
      found = pageIndexDirectory05() + "/" + n;
      break;
    }
  }
  closedir(d);
  return found;
}

void testPredictionSeedHeap(){
 resetRuntime();
 const string chapter=chapterUrl("seed-heap"),file="Online - seed-heap.cbz";
 List urls;for(size_t i=0;i<policy::kMaxPages;++i)urls.push_back(gBase+"/img/seed-"+to_string(i)+"/"+string(800,'x')+".jpg");
 check(manga_online::Prepare(file,chapter,urls),"real current virtual index");
 check(manga_online::Prime15(chapter,urls[5],readFile(gJpegPath)),"selected page already warm");
 prediction17.select(chapter);prediction17.page=5;prediction17.total=800;
 List owned=urls;const uint64_t before=network_buffer_guard::TestAvailableBytes().load();
 network_buffer_guard::TestAvailableBytes().store(network_buffer_guard::kSpareHeapBytes+128*1024);
 const bool refused=!prediction17.seed(chapter,urls,osGetTime())&&prediction17.job.urls.empty()&&!prediction17.job.handle;
 fprintf(stderr,"prediction_seed_lowheap_refused=%d rows=%zu\n",refused,prediction17.job.urls.size());
 check(refused,"optional predictive URL list copy is declined under low heap");
 const bool moved=prediction17.seedOwned(chapter,move(owned),osGetTime());
 check(moved&&owned.empty()&&prediction17.job.urls==urls&&prediction17.job.imageUrl==urls[5]&&!prediction17.job.handle,"already-owned index moves despite denied copy and preserves warm page");
 network_buffer_guard::TestAvailableBytes().store(before);
 prediction17.reset();prediction17.select(chapter);prediction17.page=5;prediction17.total=800;
 check(prediction17.seed(chapter,urls,osGetTime())&&prediction17.job.urls==urls,"borrowed prediction retries after memory recovers");
 prediction17.reset();MangaStop15();
 puts("PASS prediction seed low heap, disk ownership, exact warm page and retry");
}

void testOwnedPageIndex(){
 resetRuntime();
 const string priorFile="Online - owned-prior.cbz",priorChap=chapterUrl("owned-prior"),priorUrl=imageUrl("owned-prior",1);
 const string nextFile="Online - owned-next.cbz",nextChap=chapterUrl("owned-next"),nextTarget=string(manga_online::Folder())+"/"+nextFile;
 check(manga_online::Prepare(priorFile,priorChap,{priorUrl}),"prior identity");
 List owned;for(size_t i=0;i<policy::kMaxPages;++i)owned.push_back(gBase+"/img/owned-"+to_string(i)+"/"+string(800,'x')+".jpg");
 const List expected=owned;const uint64_t savedAvailable=network_buffer_guard::TestAvailableBytes().load();
 network_buffer_guard::TestAvailableBytes().store(network_buffer_guard::kSpareHeapBytes+128*1024);
 const bool copyRefused=!manga_online::Prepare(nextFile,nextChap,owned);
 const bool optionalRefused=!pageListCopyAllowed15(owned);
 const bool moved=manga_online::PrepareOwned(nextFile,nextChap,owned);
 fprintf(stderr,"owned_prepare_copy_refused=%d optional_copy_refused=%d moved=%d caller_empty=%d\n",copyRefused,optionalRefused,moved,(int)owned.empty());
 check(copyRefused&&optionalRefused&&moved&&owned.empty(),"reuse caller allocation when redundant URL copies exceed heap budget");
 network_buffer_guard::TestAvailableBytes().store(savedAvailable);
 vector<CbzPageEntry> rows;check(manga_online::Index(nextTarget,&rows)&&rows.size()==expected.size(),"moved online list remains indexable");
 for(size_t i=0;i<rows.size();++i)check(rows[i].path==expected[i]&&rows[i].normalized_path==nextChap,"exact moved page URL");
 List invalid={gBase+"/img/"+string(2200,'x')};const List exactInvalid=invalid;
 check(!manga_online::PrepareOwned("invalid",nextChap,invalid)&&invalid==exactInvalid&&manga_online::Index(nextTarget,&rows),"invalid owned list remains with caller and prior identity intact");
 MangaStop15();
 puts("PASS owned page URL transfer, optional copy guard, exact index and failure ownership");
}

void testOnlinePageIdentity(){
 resetRuntime();
 const string a="https://fixture.invalid/page/0b182946287218b0",b="https://fixture.invalid/page/5312a3e0a19e7ff3",other="https://fixture.invalid/page/other";
 const string file="Online - identities.cbz",chapter="https://fixture.invalid/chapter",nextFile="Online - next identities.cbz",nextChapter=chapter+"/next";
 List urls(160,other);urls[3]=urls[157]=a;
 const auto h=online_page_identity::Hash(a);check(h==online_page_identity::Hash(b),"genuine FNV32 collision fixture");
 auto index=online_page_identity::Build(urls);size_t matches=0;
 online_page_identity::Visit(index,urls,a,h,[&](size_t i){if(i==3||i==157)++matches;return false;});
 check(matches==2&&online_page_identity::Contains(index,urls,a,h)&&!online_page_identity::Contains(index,urls,b,h),"collision safe exact duplicates");
 check(manga_online::Prepare(file,chapter,urls),"indexed virtual chapter");
 const string jpeg=readFile(gJpegPath);check(manga_online::Prime15(chapter,a,jpeg)&&!manga_online::Prime15(chapter,b,jpeg),"real service membership exact despite collision");
 CbzPageEntry e;e.path=b;e.normalized_path=chapter;manga_online::SharedBytes bytes;
 check(!manga_online::ReadShared(e,&bytes,format_limits::kMaxCbzPageEntryBytes)&&!bytes,"colliding unknown URL rejected before network");
 check(manga_online::Prepare(nextFile,nextChapter,{b},true)&&manga_online::Prime15(nextChapter,b,jpeg),"next small fallback identity");
 check(manga_online::RollbackPreparedTransition()&&manga_online::Prime15(chapter,a,jpeg)&&!manga_online::Prime15(chapter,b,jpeg),"rollback restores exact large page index");
 vector<CbzPageEntry> rows;check(manga_online::Index(string(manga_online::Folder())+"/"+file,&rows)&&rows.size()==160&&rows[3].path==a&&rows[157].path==a,"duplicates and original order preserved");
 MangaStop15();
 puts("PASS indexed service exact collision, duplicate pages, fallback and rollback");
}

void testOnlinePrepareHeapGuard(){
 resetRuntime();
 const string priorFile="Online - prepare-prior.cbz",priorChapter=chapterUrl("prepare-prior"),priorUrl=imageUrl("prepare-prior",1);
 const string priorTarget=string(manga_online::Folder())+"/"+priorFile;
 const string nextFile="Online - prepare-next.cbz",nextChapter=chapterUrl("prepare-next"),nextTarget=string(manga_online::Folder())+"/"+nextFile;
 List urls;for(size_t i=0;i<policy::kMaxPages;++i)urls.push_back(gBase+"/img/prepare-"+to_string(i)+"/"+string(800,'x')+".jpg");
 manga_online::Prepare(priorFile,priorChapter,{priorUrl});
 check(manga_online::Prime15(priorChapter,priorUrl,readFile(gJpegPath)),"prior page cached");
 CbzPageEntry priorEntry;priorEntry.path=priorUrl;priorEntry.normalized_path=priorChapter;
 vector<CbzPageEntry> entries;
 const uint64_t savedAvailable=network_buffer_guard::TestAvailableBytes().load();
 network_buffer_guard::TestAvailableBytes().store(network_buffer_guard::kSpareHeapBytes+128*1024);
 const bool refused=!manga_online::Prepare(nextFile,nextChapter,urls);
 const bool sameOk=manga_online::Prepare(priorFile,priorChapter,{priorUrl});
 network_buffer_guard::TestAvailableBytes().store(savedAvailable);
 const bool preserved=manga_online::Index(priorTarget,&entries)&&entries.size()==1&&entries[0].path==priorUrl&&manga_online::CachedPage(priorEntry);
 fprintf(stderr,"online_prepare_prior_preserved=%d\n",(int)preserved);
 check(refused&&sameOk&&preserved,"low-heap new chapter does not replace prior virtual identity/cache; unchanged identity still usable");
 check(manga_online::Prepare(nextFile,nextChapter,urls),"valid new chapter prepared after memory recovers");
 check(manga_online::Index(nextTarget,&entries)&&entries.size()==800,"new chapter retries after heap returns");
 check(!manga_online::Index(priorTarget,&entries),"successful new chapter invalidates prior identity");
 puts("PASS transactional prepare preserves old chapter on low heap; valid retry switches identity");
}

void testOnlineIndexHeapGuard(){
 resetRuntime();
 const string file="Online - heap-index.cbz",chapter=gBase+"/chapter/heapsafe-"+string(430,'r');
 const string target=string(manga_online::Folder())+"/"+file;
 List urls;for(size_t i=0;i<policy::kMaxPages;++i)urls.push_back(gBase+"/img/heap-"+to_string(i)+"/"+string(800,'x')+".jpg");
 manga_online::Prepare(file,chapter,urls);
 vector<CbzPageEntry> entries;
 const uint64_t savedAvailable=network_buffer_guard::TestAvailableBytes().load();
 network_buffer_guard::TestAvailableBytes().store(network_buffer_guard::kSpareHeapBytes+128*1024);
 bool memoryFailure=false;
 const bool low=manga_online::Index(target,&entries,&memoryFailure);
 fprintf(stderr,"online_index_lowheap_accepted=%d rows=%zu memory=%d\n",(int)low,entries.size(),(int)memoryFailure);
 check(!low&&memoryFailure&&entries.empty(),"low-heap online index declines before 800 URL/reference allocations");
 network_buffer_guard::TestAvailableBytes().store(savedAvailable);
 check(manga_online::Index(target,&entries,&memoryFailure)&&!memoryFailure&&entries.size()==urls.size(),"same index retries after memory returns");
 memoryFailure=true;check(!manga_online::Index("manga-online:/invalid",&entries,&memoryFailure)&&!memoryFailure,"invalid identity is not reported as memory pressure");
 for(size_t i=0;i<entries.size();++i)check(entries[i].path==urls[i]&&entries[i].normalized_path==chapter&&entries[i].offset==0&&entries[i].uncompressed_size==0,"exact virtual page index fields and order");
 List oversized=urls;oversized.push_back(urls[0]);
 check(!manga_online::Prepare(file,chapter,oversized),"oversized page count rejected before identity replacement");
 check(!online_page_index::Build(oversized,chapter,entries)&&entries.empty(),"oversized online index count rejected");
 const List longUrl={gBase+"/img/"+string(2200,'x')};
 check(!manga_online::Prepare(file,chapter,longUrl),"oversized URL rejected before identity replacement");
 check(!online_page_index::Build(longUrl,chapter,entries)&&entries.empty(),"oversized online index URL rejected");
 manga_online::Prepare(file,chapter,urls);
 check(manga_online::Index(target,&entries)&&entries.size()==800,"valid online index still opens after rejected data");
 puts("PASS 800 online pages; guarded low heap, exact fields/order, count and URL cap, retry");
}

void testPageIndexDirectoryCompatibility(){
 resetRuntime();
 const string parent=seriesUrl("legacy-page-cache"),chapter=chapterUrl("legacy-page-cache");
 const string legacy=path(pageIndexName05(parent,chapter)),current=pageIndexFile05(parent,chapter);
 List urls={imageUrl("legacy-page-cache",1),imageUrl("legacy-page-cache",2)};
 const string old=to_string((unsigned long long)time(nullptr))+"\n2\n"+parent+"\n"+chapter+"\n"+serializeList15(urls);
 check(writeSyncedText(legacy,old),"valid flat legacy index fixture");
 List rows;check(loadPageIndex05(parent,chapter,rows,2)&&rows==urls&&!fileExists(current),"legacy read when dedicated absent");
 check(samePageIndexOnDisk05(parent,chapter,urls),"fresh legacy comparison still exact");
 for(int i=0;i<600;++i)check(writeSyncedText(path("fixture-unrelated-"+to_string(i)),"fixture"),"unrelated base directory fixture");
 testPageIndexTrimVisits15=0;List newer={imageUrl("legacy-page-cache",3),imageUrl("legacy-page-cache",4)};
 bool trimmed=false;check(savePageIndex05Pure05(parent,chapter,newer,trimmed)&&fileExists(current),"new cache written to dedicated directory");
 check(testPageIndexTrimVisits15<=4&&readFile(legacy)==old,"trim scans dedicated only; legacy untouched");
 check(loadPageIndex05(parent,chapter,rows,2)&&rows==newer,"dedicated preferred");
 const string bad=to_string((unsigned long long)time(nullptr))+"\n2\n"+parent+"\n"+chapter+"\ninvalid\n";
 check(writeSyncedText(current,bad)&&!loadPageIndex05(parent,chapter,rows,2)&&rows.empty(),"malformed dedicated primary does not fall back to stale legacy");
 check(readFile(current)==bad&&readFile(legacy)==old,"bad cache read never mutates old/new");
 invalidateIndex05(chapter);
 check(!fileExists(current)&&!fileExists(legacy),"chapter invalidation removes both cache generations");
 resetRuntime();
 puts("PASS dedicated page index, exact legacy fallback, bounded trim, invalid primary and dual invalidation");
}

void testPageIndexStrictGuard(){
 resetRuntime();
 const string parent=seriesUrl("strict-index"),chapter=chapterUrl("strict-index"),file=pageIndexFile05(parent,chapter);
 List expected={imageUrl("strict-index",1),imageUrl("strict-index",2),imageUrl("strict-index",3)};
 check(savePageIndex05(parent,chapter,expected),"write known page index");
 const string valid=readFile(file);
 List rows;check(loadPageIndex05(parent,chapter,rows,3)&&rows==expected,"valid exact ordered URLs");
 auto writeRaw=[&](const string&raw){std::ofstream out(file,std::ios::binary|std::ios::trunc);out.write(raw.data(),raw.size());out.close();check(bool(out),"write damaged index fixture");};
 const string stamp=to_string((unsigned long long)time(nullptr));const string head=stamp+"\n3\n"+parent+"\n"+chapter+"\n";
 const string list=serializeList15(expected);
 vector<string> invalid={
  head+"invalid row\n"+list,
  head+list+expected[0]+"\n",
  stamp+"junk\n3\n"+parent+"\n"+chapter+"\n"+list,
  stamp+"\n3x\n"+parent+"\n"+chapter+"\n"+list,
  head+list.substr(0,list.size()-1),
  head+expected[0]+"\n"+string(1050,'a')+"\n"+expected[1]+"\n"+expected[2]+"\n",
  head+expected[0]+"\nhttps:// invalid\n"+expected[2]+"\n"};
 string embedded=head+expected[0];embedded.push_back('\0');embedded+="bad\n"+expected[1]+"\n"+expected[2]+"\n";invalid.push_back(embedded);
 int rejected=0;
 for(const auto&bad:invalid){writeRaw(bad);rows={"old"};if(!loadPageIndex05(parent,chapter,rows,3)&&rows.empty()&&!samePageIndexOnDisk05(parent,chapter,expected))++rejected;check(readFile(file)==bad,"bad cache never modified by read");}
 fprintf(stderr,"strict_page_index_rejected=%d/%zu\n",rejected,invalid.size());
 check(rejected==(int)invalid.size(),"all malformed indexes rejected instead of page reorder");
 writeRaw(valid);network_buffer_guard::TestAvailableBytes().store(1024);
 check(!loadPageIndex05(parent,chapter,rows,3)&&rows.empty(),"cache read declined under heap pressure");
 network_buffer_guard::TestAvailableBytes().store(std::numeric_limits<uint64_t>::max());
 check(loadPageIndex05(parent,chapter,rows,3)&&rows==expected&&samePageIndexOnDisk05(parent,chapter,expected),"valid cache restored after pressure");
 check(!loadPageIndex05(parent,chapter,rows,2)&&rows.empty(),"expected count must match");
 puts("PASS strict page index: eight malformed inputs, exact order, count and low-heap retry");
}

void testDiskIndex() {
  resetRuntime();
  const std::string parent = gBase + "/manga/1/disk-series";
  const std::string chap = chapterUrl("disk-series");
  saveProgress(parent, chap, 1, 4);
  configureDirect(parent, {chap}, 0);
  const std::string first = openSessionDirect("grid");
  check(!first.empty(), "disk index initial open");
  check(statCount("/chapter/disk-series") == 1, "disk index initial fetch");
  // The reconstructible chapter index is intentionally persisted on the
  // deferred worker; opening the reader is not a completion barrier.
  // Drain without discarding the index before testing disk persistence.
  persistDrainAllMain(false);
  const std::string file = findPageIndexFile();
  check(!file.empty(), "chapter index persisted to SD");
  MangaStop15();

  resetRuntime();
  prediction17.select(chap);
  hostAdvance(400);
  gridPredict18(parent, chap, false);
  check(prediction17.valid(chap), "disk index seeds grid prediction");
  check(logText("r07.log").find("stage=grid_disk") != std::string::npos,
        "grid disk index telemetry");
  for (int i = 0; i < 200 && prediction17.job.images16.empty(); ++i) {
    prediction17.pump();
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  check(!prediction17.job.images16.empty(), "grid disk prediction image fetched");
  check(statCount("/chapter/disk-series") == 1,
        "grid disk prediction avoids chapter HTTP");
  MangaStop15();

  resetRuntime();
  configureDirect(parent, {chap}, 0);
  const std::string second = openSessionDirect("grid");
  check(second == first, "disk index reopen target");
  check(statCount("/chapter/disk-series") == 1,
        "fresh chapter index reused across restart");
  check(logText("r07.log").find("stage=index_disk") != std::string::npos,
        "disk index telemetry");
  check(readAndDraw(second, 1), "disk index restored page read");
  MangaStop15();

  // Expired indices must be ignored; a parent mismatch is rejected as well.
  auto rewrite = [&](bool expire, bool wrongParent) {
    std::ifstream in(file);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) lines.push_back(line);
    check(lines.size() >= 4, "index file encoding");
    if (expire) lines[0] = std::to_string((unsigned long long)time(nullptr) - 7ULL * 3600ULL);
    if (wrongParent) lines[2] = gBase + "/manga/1/wrong-parent";
    std::ofstream out(file, std::ios::trunc);
    for (const auto &l : lines) out << l << "\n";
  };
  rewrite(true, false);
  resetRuntime();
  configureDirect(parent, {chap}, 0);
  check(openSessionDirect("grid") == first, "expired index falls back to network");
  check(statCount("/chapter/disk-series") == 2, "expired index refetched");
  MangaStop15();

  rewrite(false, true);
  resetRuntime();
  configureDirect(parent, {chap}, 0);
  check(openSessionDirect("grid") == first, "wrong parent rejected");
  check(statCount("/chapter/disk-series") == 3, "wrong parent refetched");
  MangaStop15();

  // Retention keeps at most eight chapter index files.
  List urls = {imageUrl("trim", 1), imageUrl("trim", 2)};
  for (int i = 0; i < 10; ++i) {
    const std::string p = gBase + "/manga/1/trim-" + std::to_string(i);
    check(savePageIndex05(p, chapterUrl("trim"), urls), "index save under cap");
  }
  int count = 0;
  DIR *d = opendir(pageIndexDirectory05().c_str());
  check(d != nullptr, "index directory readable");
  while (auto e = readdir(d)) {
    std::string n = e->d_name;
    if (n.compare(0,8,"pageurls") == 0) ++count;
  }
  closedir(d);
  check(count > 0 && count <= kPageIndexMax, "at most eight retained indices");
}

void revisionCase(const std::string &name){
  resetRuntime();
  const auto parent=seriesUrl("revision"),chap=chapterUrl(name.c_str());
  saveProgress(parent,chap,1,4);
  prediction17.select(chap);hostAdvance(400);gridPredict18(parent,chap,false);
  if(name!="partialindex-trickle"){
    check(waitUntil([&]{prediction17.pump();return prediction17.valid(chap);}),"predictive index");
    check(prediction17.page==(name=="three_changed"?0:1),"same page-count rule as reader");
  }
  configureDirect(parent,{chap},0);
  auto target=openSessionDirect("grid");
  check(!target.empty(),"revision open");
  std::vector<CbzPageEntry> entries;
  check(manga_online::Index(target,&entries),"revision index");
  if(name=="abandoned"){
    List urls;for(auto &e:entries)urls.push_back(e.path);
    manga_online::Prepare(target.substr(14),chap,urls);
    check(logText("r07.log").find("stage=release_transfer")!=std::string::npos,"abandoned transfer released on identical reopen");
  }
  int page=name=="three_changed"?0:1;
  check(readAndDraw(target,page),"revision read");
  check(statCount("/chapter/"+name)==1,"one index request");
  check(statCount("/img/"+name+"/p"+std::to_string(page+1)+".jpg")==
        (name=="retryonce"?2:1),"one request except interrupted transfer");
  if(name=="three_changed")check(!statCount("/img/three_changed/p2.jpg"),"no request for stale page");
  if(name=="retryonce")check(logText("r07_http.log").find("prediction_fallback")!=std::string::npos,"explicit recovery");
  Prediction17 second;second.chapter=chap;second.page=page;second.total=(int)entries.size();
  List urls;for(auto &e:entries)urls.push_back(e.path);
  second.seed(chap,urls,osGetTime());
  check(!second.job.handle,"cached image suppresses new prediction");
  saveProgress(parent,chap,page,(int)entries.size());
  prediction17.select(chap);hostAdvance(400);gridPredict18(parent,chap,false);
  check(prediction17.valid(chap)&&!prediction17.job.handle,"grid reuses index and page");
  audit19::drawRequest(page);hostAdvance(5);audit19::finish(page);
  check(logText("r07.log").find("stage=ready page=")!=std::string::npos,"later turn logged");
}
void menuRoundTrip20(bool fast){
 resetRuntime();const auto parent=seriesUrl("round"),a=chapterUrl("round-a"),b=chapterUrl("round-b");
 saveProgress(parent,a,2,4);
 prediction17.select(a);hostAdvance(401);gridPredict18(parent,a,false);
 check(waitUntil([&]{prediction17.pump();return !prediction17.job.images16.empty();}),"A warmed");
 prediction17.select(b);hostAdvance(401);gridPredict18(parent,b,false);
 check(waitUntil([&]{prediction17.pump();return !prediction17.job.images16.empty();}),"B warmed");
 prediction17.select(a);
 if(!fast){hostAdvance(401);gridPredict18(parent,a,false);}
 configureDirect(parent,{a},0);
 auto target=openSessionDirect("grid");
 check(readAndDraw(target,2),"A reopened");
 check(statCount("/chapter/round-a")==1&&statCount("/img/round-a/p3.jpg")==1,"A index and page fetched once");
 check(logText("r07.log").find("stage=menu_hit")!=std::string::npos,"menu reuse logged");
}
void limits20(){
 Prediction17 p;
 auto fill=[&](const string &name,int bytes){
  p.select(name);p.chapter=name;p.job.prepared=name;p.job.stamp=osGetTime();
  p.job.urls={name+"/a",name+"/b"};p.job.imageUrl=p.job.urls[0];
  p.job.images16[p.job.imageUrl].assign(bytes,'x');
 };
 fill("A",1800000);fill("B",1800000);p.select("C");
 check(p.recent[0].charge()+p.recent[1].charge()<=p.menuCap(),"bounded menu");
 check(!p.recover("A",0,2),"old entry evicted");
 check(!p.recover("B",1,2),"different page rejected");
 hostAdvance(91000);check(!p.recover("B",0,2),"expired rejected");
 fill("D",128);p.select("E");p.forget();check(!p.recover("D",0,2),"menu exit");
}
void repairCase21(){
 resetRuntime();
 const string u=P+"/manga/11/takopi",v=K+"/manga/takopi.99";
 const string old=P+"/chapters/11-1/takopi-chapter-2",next=P+"/chapters/11-9/takopi-chapter-2.0";
 struct Fake{
  map<string,string> data;
  bool get(string url,string &html,string,string*,long,u64 end){
   if(end<=osGetTime()||!data.count(url))return false;
   html=data[url];return true;
  }
 } net;
 Progress12 savepoint;savepoint.page=1;savepoint.count=2;
 Repair21 fixed;
 net.data[u]="<a href='"+next+"'>";
 net.data[next]="<img class='js-page' src='https://x/1'><img class='js-page' src='https://x/2'>";
 auto repair=[&](List known){return repair21(net,u,old,savepoint,osGetTime()+9000,known,fixed);};
 check(repair({})&&fixed.chapter==next,"renamed exact chapter");
 net.data[u]+="<a href='"+old+"'>";
 check(!repair({}),"ambiguous numbers blocked");
 net.data[u]="<a href='/chapters/11-1/takopi-chapter-1'>";
 check(!repair({}),"chapter one cannot replace chapter two");
 net.data[v]="<a href='"+v+"/c2'>";
 net.data[v+"/c2"]="thzq=['https://x/1','https://x/2']";
 check(repair({v})&&fixed.parent==v,"known alternate");
 check(!repair({v,K+"/manga/takopi.88"}),"ambiguous alternate");
 const string query=K+"/page/1?search=takopi&search_by=m_name";
 net.data[query]="<a href='"+v+"'>";
 check(repair21(net,u,old,savepoint,osGetTime()+9000,{},fixed,true)&&fixed.parent==v,"uncached timeout P to K");
 net.data[P+"/search?q=takopi"]="<a href='"+u+"'>";
 net.data[u]="<a href='"+next+"'>";
 check(repair21(net,v,v+"/c2",savepoint,osGetTime()+9000,{},fixed,true)&&fixed.parent==u,"uncached timeout K to P");
 net.data.erase(u);
 net.data[query]+="<a href='/manga/takopi.88'>";
 check(!repair({}),"ambiguous search");
 net.data[query]="<a href='/manga/takopii-no-genzai.99'>";
 check(discover22(net,P+"/manga/11/takopis-original-sin",osGetTime()+9000)==K+"/manga/takopii-no-genzai.99","Takopi alias");
 savepoint.count=36;check(!repair({v}),"different page count");
 check(repair21(net,u,old,savepoint,osGetTime()+9000,{v},fixed,true,true)&&fixed.parent==v,"alternate can offer restart");
 string feed=u,body;
 net.data[query]="<a href='"+v+"'>";
 check(fetchSeries(net,feed,body,"").size()==1&&feed==v,"feed uncached fallback");
 savepoint.count=2;cancel=true;check(!repair({v}),"cancel recovery");
 cancel=false;
 Probe23 result;
 net.data[K+"/page/1?search=vagabond&search_by=m_name"]="<a href='"+v+"'>";
 net.data["https://x/1"]=string("\xff\xd8\xff")+string(50,'x');
 check(!probe23(net,K,result,osGetTime()+9000)&&result.stage=="Imagen","incomplete jpeg is not a valid image");
 net.data["https://x/1"]=readFile(gJpegPath);
 check(probe23(net,K,result,osGetTime()+9000),"K probe");
 net.data[P+"/search?q=vagabond"]="<a href='"+u+"'>";
 net.data[u]="<a href='"+next+"'>";
 check(probe23(net,P,result,osGetTime()+9000),"P probe");
 net.data["https://x/1"]=string(80,'x');
 check(!probe23(net,P,result,osGetTime()+9000)&&result.stage=="Imagen","invalid image");
 health23(K,true,100);
 health23(P,false,100,6,0);
 check(budget23(P,101)==4800,"single DNS failure does not penalize");
 health23(P,false,102,0,503);
 check(budget23(P,103)==4000,"second transport failure keeps a TLS-sized budget");
 health23(P,true,104);
 health23(P,false,105,0,200);
 check(budget23(P,106)==4800,"parsing failure does not penalize");
 health23(P,false,107);
 check(budget23(P,108)==4000&&budget23(P,60108)==4800,"cooldown");
 health23(K,false,102);check(budget23(P,103)==4800,"both unavailable");
 health23(K,true,104);health23(P,true,104);
 health23(K,false,200,CURLE_OPERATION_TIMEDOUT,0);
 check(retry23[providerIndex23(K)]==200+15000,"timeout gets a short cooldown");
 health23(K,true,201);
 audit19::toggle23();check(!audit19::logging23(),"logs disabled");audit19::toggle23();
 string name=filename(u,next);staged21={u,name,next};
 check(save("resume"+idof(u),{u,filename(u,old),old}),"seed old mark");
 commit21();check(load("resume"+idof(u))[2]==old,"unseen page cannot commit");
 shown12().file="Online - "+name;shown12().shown(shown12().file.c_str(),1,2,false);commit21();
 check(load("resume"+idof(u))[2]==old&&!shown12().hasPresented(),"waiting or failed image cannot commit staged chapter");
 shown12().shown(shown12().file.c_str(),0,2,true);
 shown12().shown(shown12().file.c_str(),1,2,false);commit21();
 check(readProgress(shown12().file).page==0&&shown12().page==1&&shown12().presentedPage==0,"last valid displayed page committed, attempted position retained");
 shown12().shown(shown12().file.c_str(),1,2,true);staged21={u,name,next};commit21();
 check(load("resume"+idof(u))[2]==next&&readProgress(shown12().file).page==1,"commit on display");
}
void transferRestart21(){
 resetRuntime();auto parent=seriesUrl("resume"),ch=chapterUrl("trickle-restart");
 prediction17.select(ch);hostAdvance(401);gridPredict18(parent,ch,false);
 check(waitUntil([&]{prediction17.pump();return prediction17.valid(ch)&&!prediction17.job.body.empty();}),"partial body present");
 configureDirect(parent,{ch},0);auto target=openSessionDirect("grid");
 vector<CbzPageEntry> entries;check(manga_online::Index(target,&entries),"restart index");
 vector<unsigned char> data;std::atomic<bool> interrupted{true};
 check(!manga_online::Read(entries[0],&data,3000000,&interrupted),"pre-cancelled reader does not claim transfer");
 interrupted.store(false);std::thread interrupt([&]{std::this_thread::sleep_for(std::chrono::milliseconds(20));interrupted.store(true,std::memory_order_release);});
 const bool partial=manga_online::Read(entries[0],&data,3000000,&interrupted);interrupt.join();
 check(!partial&&data.empty(),"claimed transfer paused while in flight");
 check(readAndDraw(target,0),"replacement reader completes");
 check(statCount("/img/trickle-restart/p1.jpg")==1,"one HTTP request across restart");
 check(logText("r07_http.log").find("transfer_park")!=string::npos,"preserved partial transfer");
}
void stalledSession20(){
 resetRuntime();
 auto u=seriesUrl("stall20"),ch=chapterUrl("stall20");
 configureDirect(u,{ch},0);closeNotice20=true;
 auto start=std::chrono::steady_clock::now();
 auto target=openSessionDirect("history");
 auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count();
 closeNotice20=false;
 check(target.empty()&&ms>=8000&&ms<11000,"opening uses shared 9 second deadline");
 check(statCount("/chapter/stall20")==1&&statCount("/manga/1/stall20")==0,"no series retry on timeout");
 check(logText("r07.log").find("stage=index_failed")!=std::string::npos,"record failure before notice");
 std::printf("stall20 host_ms=%lld series_retries=0\n",(long long)ms);
}
void deadline20(){
 resetRuntime();Network net;string data;
 check(remaining20(5000,3500)==1500&&remaining20(5000,5000)==0,"shared budget");
 check(!net.get(chapterUrl("slowindex-deadline"),data,"",nullptr,9,osGetTime()+150),"bounded curl");
 check(net.lastResult==CURLE_OPERATION_TIMEDOUT,"curl timeout");
 check(!net.get(chapterUrl("unused"),data,"",nullptr,9,osGetTime()),"expired skipped");
 check(statCount("/chapter/unused")==0,"no expired request");
 check(net.get(chapterUrl("deadline-ok"),data),"normal timeout restored");
}
} // namespace

struct FakeL{
 map<string,string> data;
 map<string,long> delay_ms;
 int lastResult=CURLE_OK;
 bool get(string url,string &html,string,string*,long timeout,u64 end){
  auto it=data.find(url);
  if(it==data.end())return false;
  long avail=end==0?timeout*1000L:std::min<long>(9000L,(long)end-(long)osGetTime());
  long d=0;auto di=delay_ms.find(url);if(di!=delay_ms.end())d=di->second;
  if(d>avail){lastResult=CURLE_OPERATION_TIMEDOUT;return false;}
  if(d>0)this_thread::sleep_for(std::chrono::milliseconds(d));
  html=it->second;return true;
 }
};
void probeLeerCapituloSlow(){
 resetRuntime();
 const string root=envOrDie("AUDIT23_ROOT");
 ifstream sf(root+"/tests/r07/fixtures/lc_search.html"),bf(root+"/tests/r07/fixtures/lc_berserk.html"),cf(root+"/tests/r07/fixtures/lc_ch1.html");
 string search((istreambuf_iterator<char>(sf)),{}),series((istreambuf_iterator<char>(bf)),{}),chapter((istreambuf_iterator<char>(cf)),{});
 const char *jp=getenv("AUDIT23_JPEG");
 ifstream jf(jp?jp:"tests/audit10/bands.jpg");
 string jpeg((istreambuf_iterator<char>(jf)),{});
 const string seriesUrl=links(search,L).front();
 const string chapterUrl=links(series,base(seriesUrl),seriesUrl).front();
 FakeL net;
 net.data[L+"/manga/?q=vagabond"]=search;
 net.data[seriesUrl]=series;
 net.data[chapterUrl]=chapter;
 net.delay_ms[chapterUrl]=6600;
 for(auto &u:pages(chapter,L)){net.data[u]=jpeg;net.delay_ms[u]=10000;}
 Probe23 old;
 bool oldOk=probe23(net,L,old,osGetTime()+15000,9L);
 check(!oldOk&&old.stage=="Imagen"&&net.lastResult==CURLE_OPERATION_TIMEDOUT,"old 15s LeerCapitulo probe fails at image with curl=28");
 net.lastResult=CURLE_OK;
 Probe23 neu;
 bool neuOk=probe23(net,L,neu,osGetTime()+35000,25L);
 check(neuOk&&neu.stage=="OK","new 35s/25s LeerCapitulo probe passes slow image");
}
struct FakeInmangaNet {
  map<string,string> data;
  map<string,long> delay_ms;
  vector<pair<string,u64>> requested;
  int lastResult=CURLE_OK;
  long lastStatus=200;
  long avail(u64 end,long timeout)const{
    return end==0?timeout*1000L:min<long>(9000L,(long)end-(long)osGetTime());
  }
  bool get(string url,string &html,string,string*,long timeout,u64 end){
    requested.push_back({url,end});
    auto it=data.find(url);if(it==data.end())return false;
    long a=avail(end,timeout);if(a<=0){lastResult=CURLE_OPERATION_TIMEDOUT;return false;}
    long ms=0;auto di=delay_ms.find(url);if(di!=delay_ms.end())ms=di->second;
    if(ms>a){lastResult=CURLE_OPERATION_TIMEDOUT;return false;}
    if(ms>0)this_thread::sleep_for(std::chrono::milliseconds(ms));
    lastResult=CURLE_OK;lastStatus=200;
    html=it->second;return true;
  }
  bool post(string url,const string &,string &dest,string,string*,long timeout,u64 end){
    requested.push_back({url,end});
    auto it=data.find(url);if(it==data.end())return false;
    if(avail(end,timeout)<=0){lastResult=CURLE_OPERATION_TIMEDOUT;return false;}
    lastResult=CURLE_OK;lastStatus=200;
    dest=it->second;return true;
  }
};
string fixture(const string &rel){
  const string root=envOrDie("AUDIT23_ROOT");
  ifstream f(root+"/tests/r07/fixtures/"+rel,std::ios::binary);
  if(!f)std::fprintf(stderr,"missing fixture %s\n",rel.c_str());
  return string((istreambuf_iterator<char>(f)),{});
}
void openInMangaSeries(){
  resetRuntime();
  const string search=fixture("in_search2.html"),chapterList=fixture("in_chapters.json");
  const string chapterHtml=fixture("in_ch1.html"),controls=fixture("in_controls.html");
  const string seriesPage=I+"/ver/manga/Berserk/5cc13fca-2e10-41e7-bbca-d70353d6a55a";
  check(links(search,I).size()==1&&links(search,I).front()==seriesPage,"InManga search fixture link");
  // A real series page has no chapter anchors at all; only the cover.
  const string html="<html><head><meta property='og:image' content='https://cdn1.intomanga.com/i/m/5cc/t/o/5cc'></head>"
    "<body><a href='/ver/manga/Berserk/5cc13fca-2e10-41e7-bbca-d70353d6a55a'>Berserk</a></body></html>";
  check(links(html,I,seriesPage).empty(),"InManga series page has no chapter links");
  const string uuid=last(withoutSlash(seriesPage));
  const string getallUrl=I+"/chapter/getall?mangaIdentification="+uuid;
  FakeInmangaNet net;
  net.data[seriesPage]=html;
  net.data[getallUrl]=chapterList;
  string feed=seriesPage,body;
  auto list=fetchSeries(net,feed,body,"");
  check(list.size()==387,"fetchSeries InManga returns 387 chapters from getall");
  check(feed==seriesPage,"fetchSeries keeps the InManga series URL");
  check(body==html,"series page HTML preserved for synopsis and cover");
  bool asked=false;u64 askedEnd=0;
  for(const auto &r:net.requested)if(r.first==getallUrl){asked=true;askedEnd=r.second;}
  check(asked,"fetchChapters requested the InManga chapter API");
  check(askedEnd!=0,"getall receives a deadline");
  check(!list.empty()&&starts(list.front(),I+"/ver/manga/Berserk/"),"chapter URL form");
  check(num(list.front())[0]=='0'||num(list.front())[0]=='1',"chapter number parsed");
  const string cover=extractCoverUrl(body,base(feed));
  check(cover=="https://cdn1.intomanga.com/i/m/5cc/t/o/5cc","InManga cover extracted");
  check(providerOf(cover)=='I',"InManga CDN attributed to I");
  const string chapter=list.front(),id=last(withoutSlash(chapter));
  const string controlsUrl=I+"/chapter/chapterIndexControls?identification="+id;
  net.data[chapter]=chapterHtml;
  net.data[controlsUrl]=controls;
  auto pagesList=fetchPages(net,chapter,chapterHtml,osGetTime()+9000,9L);
  check(pagesList.size()==92,"fetchPages InManga returns 92 pages");
  check(starts(pagesList.front(),"https://cdn1.intomanga.com/i/m/"),"InManga page URL form");
  FakeInmangaNet expired;expired.data[chapter]=chapterHtml;expired.data[controlsUrl]=controls;
  check(fetchPages(expired,chapter,chapterHtml,osGetTime()-1,9L).empty(),"expired deadline stops fetchPages");
}
void probeInMangaSlow(){
  resetRuntime();
  const string search=fixture("in_search2.html"),chapterList=fixture("in_chapters.json");
  const string chapterHtml=fixture("in_ch1.html"),controls=fixture("in_controls.html");
  const char *jp=getenv("AUDIT23_JPEG");
  ifstream jf(jp?jp:"tests/audit10/bands.jpg",std::ios::binary);
  const string jpeg((istreambuf_iterator<char>(jf)),{});
  check(jpeg.size()>32&&jpeg[0]==(char)0xff&&jpeg[1]==(char)0xd8,"jpeg fixture");
  const string seriesPage=links(search,I).front();
  const string uuid=last(withoutSlash(seriesPage));
  const string getallUrl=I+"/chapter/getall?mangaIdentification="+uuid;
  auto chapters=inmangaChapters(chapterList,seriesPage);
  check(chapters.size()==387,"fixture chapters");
  const string ch=chapters.front(),id=last(withoutSlash(ch));
  const string controlsUrl=I+"/chapter/chapterIndexControls?identification="+id;
  auto imgs=inmangaPageUrls(controls,chapterHtml,ch);
  check(imgs.size()==92,"fixture pages");
  FakeInmangaNet net;
  net.data[I+"/manga/getMangasConsultResult"]=search;
  net.data[seriesPage]="<html><body>ficha sin enlaces de capitulos</body></html>";
  net.data[getallUrl]=chapterList;
  net.data[ch]=chapterHtml;
  net.data[controlsUrl]=controls;
  net.data[imgs.front()]=jpeg;
  net.delay_ms[imgs.front()]=10000;
  Probe23 old;
  bool oldOk=probe23(net,I,old,osGetTime()+15000,9L);
  check(!oldOk&&old.stage=="Imagen"&&net.lastResult==CURLE_OPERATION_TIMEDOUT,"old 15s/9s InManga probe fails at image");
  net.lastResult=CURLE_OK;
  Probe23 neu;
  bool newOk=probe23(net,I,neu,osGetTime()+35000,25L);
  check(newOk&&neu.stage=="OK","new 35s/25s InManga probe passes slow image");
  check(probeState23(false,15003,CURLE_OPERATION_TIMEDOUT,200,"Imagen")=="Lenta","image timeout labelled separately");
  check(probeState23(false,15003,CURLE_OPERATION_TIMEDOUT,0,"Busqueda")=="Tiempo agotado","timeout labelled separately from unreachable");
  check(probeState23(false,15003,CURLE_OK,200,"Imagen")=="Error de imagen","bad image bytes still format error");
  check(probeState23(false,15003,CURLE_RECV_ERROR,200,"Imagen")=="No disponible","other transfer error is not Lenta");
}
void liveSources(){
  resetRuntime();
  auto imageOk=[](const string &b){return b.size()>1000&&(unsigned char)b[0]==0xff&&(unsigned char)b[1]==0xd8;};
  {
    Network net;net.isolated=true;
    auto found=net.search("Berserk",I);
    check(!found.empty()&&series(found.front(),I),"live InManga search");
    const string seriesPage=found.front();
    string html;
    check(net.get(seriesPage,html,"",nullptr,12L,0),"live InManga series page");
    const string cover=extractCoverUrl(html,I);
    check(starts(cover,"https://"),"live InManga cover URL");
    string coverBytes;
    check(net.get(cover,coverBytes,seriesPage,nullptr,25L,0),"live InManga cover fetch");
    check(coverBytes.size()>1000,"live InManga cover bytes");
    string feed=seriesPage,body;
    auto chapters=fetchSeries(net,feed,body,"");
    check(chapters.size()>10,"live InManga fetchSeries chapters");
    check(feed==seriesPage,"live InManga series URL kept");
    const string chapter=chapters.front();string chHtml;
    check(net.get(chapter,chHtml,"",nullptr,12L,0),"live InManga chapter page");
    auto pageList=fetchPages(net,chapter,chHtml,0,12L);
    check(!pageList.empty(),"live InManga chapter pages");
    const string imgUrl=pageList.front();string img;
    check(net.get(imgUrl,img,chapter,nullptr,25L,0),"live InManga page image");
    check(imageOk(img),"live InManga jpeg");
    string last;
    check(net.get(pageList.back(),last,chapter,nullptr,25L,0),"live InManga last page");
    check(imageOk(last),"live InManga last jpeg");
    std::printf("live InManga series=%lu chapters=%lu pages=%lu img=%lu cover=%lu\n",
      (unsigned long)seriesPage.size(),(unsigned long)chapters.size(),
      (unsigned long)pageList.size(),(unsigned long)img.size(),(unsigned long)coverBytes.size());
  }
  for(const string &b:{K,P,L}){
    Network net;net.isolated=true;
    auto found=net.search("Berserk",b);
    check(!found.empty()&&series(found.front(),b),"live search K/P/L");
    const string seriesPage=found.front();string html;
    check(net.get(seriesPage,html,"",nullptr,12L,0),"live series page K/P/L");
    string feed=seriesPage,body;
    auto chapters=fetchSeries(net,feed,body,"");
    check(chapters.size()>1,"live chapters K/P/L");
    const string chapter=chapters.front();string chHtml;
    check(net.get(chapter,chHtml,"",nullptr,12L,0),"live chapter page K/P/L");
    auto pageList=fetchPages(net,chapter,chHtml,0,12L);
    check(!pageList.empty(),"live pages K/P/L");
    string img;
    check(net.get(pageList.front(),img,chapter,nullptr,25L,0),"live image K/P/L");
    check(img.size()>1000,"live image bytes K/P/L");
    std::printf("live %c series=%lu chapters=%lu pages=%lu img=%lu\n",providerOf(seriesPage),
      (unsigned long)seriesPage.size(),(unsigned long)chapters.size(),
      (unsigned long)pageList.size(),(unsigned long)img.size());
  }
}
void testHttpTlsReuse() {
  resetRuntime();
  audit19::begin("tls_reuse");
  const std::string chapter = gBase + "/chapter/tls-reuse";
  List urls;
  for (int i = 1; i <= 6; ++i) urls.push_back(imageUrl("tls-reuse", i));
  manga_online::Prepare("Online - tls.cbz", chapter, urls);
  std::vector<CbzPageEntry> entries(urls.size());
  for (size_t i = 0; i < urls.size(); ++i) {
    entries[i].path = urls[i];
    entries[i].normalized_path = chapter;
  }
  std::vector<unsigned char> data;
  {
    manga_online::Connection conn;
    for (int i = 0; i < 3; ++i)
      check(manga_online::Read(entries[i], &data,
                               format_limits::kMaxCbzPageEntryBytes, nullptr, &conn),
            "read with reused Connection");
  }
  for (int i = 3; i < 6; ++i)
    check(manga_online::Read(entries[i], &data,
                             format_limits::kMaxCbzPageEntryBytes, nullptr, nullptr),
          "read with fresh Connection");
  const std::string host = gBase.substr(8);
  const std::string postUrl = "https://inmanga.com@" + host + "/img/tls-post/p1.jpg";
  const std::string postRef = "https://inmanga.com@" + host + "/chapter/tls-post";
  {
    Network net;
    check(net.init(), "shared network init");
    for (int i = 0; i < 3; ++i) {
      std::string html;
      check(net.post(postUrl, "{\"generales\":[-1]}", html, postRef),
            "InManga post with share");
    }
  }
  {
    Network net;
    net.isolated = true;
    check(net.init(), "isolated network init");
    for (int i = 0; i < 3; ++i) {
      std::string html;
      check(net.post(postUrl, "{\"generales\":[-1]}", html, postRef),
            "InManga post isolated");
    }
  }
  // Measure service().lock hold for a 3 MiB primed cache hit and verify the
  // budget charges capacity (4 MiB) rather than payload (3 MiB).
  const std::string chapterBig = gBase + "/chapter/tls-big";
  List urlsBig = {imageUrl("tls-big", 1), imageUrl("tls-big", 2)};
  manga_online::Prepare("Online - big.cbz", chapterBig, urlsBig);
  std::string big=largeCompleteJpeg(readFile(gJpegPath),3u * 1024u * 1024u);
  big.reserve(4u * 1024u * 1024u);
  check(manga_online::Prime15(chapterBig, urlsBig[0], std::move(big)),
        "prime 3 MiB page with 4 MiB capacity");
  CbzPageEntry bigEntry;
  bigEntry.path = urlsBig[0];
  bigEntry.normalized_path = chapterBig;
  check(manga_online::Read(bigEntry, &data,
                           format_limits::kMaxCbzPageEntryBytes),
        "cache hit copies 3 MiB under lock");
  manga_online::Prepare("Online - big.cbz", chapterBig, urlsBig);
  audit19::flushAll();
  const std::string httpLog = logText("r07_http.log");
  std::printf("--- http_tls_reuse metrics ---\n");
  size_t pos = 0;
  while (pos < httpLog.size()) {
    size_t end = httpLog.find('\n', pos);
    if (end == std::string::npos) end = httpLog.size();
    const std::string line = httpLog.substr(pos, end - pos);
    if (line.find("transfer19") != std::string::npos ||
        line.find("menu_http") != std::string::npos ||
        line.find("lock_stats") != std::string::npos)
      std::printf("%s\n", line.c_str());
    pos = end + 1;
  }
}

void liveInmangaPrediction() {
  resetRuntime();
  Network net;
  net.isolated = true;
  auto found = net.search("Berserk", I);
  check(!found.empty() && series(found.front(), I), "live InManga search for prediction");
  const std::string seriesPage = found.front();
  std::string feed = seriesPage, body;
  auto chapters = fetchSeries(net, feed, body, "");
  check(chapters.size() > 10, "live InManga chapters for prediction");
  const std::string chapter = chapters.front();
  resetRuntime();
  prediction17.select(chapter);
  hostAdvance(400);
  gridPredict18(seriesPage, chapter, false);
  bool indexOk = false;
  for (int i = 0; i < 3000; ++i) {
    if (prediction17.job.handle) prediction17.pump(true);
    if (prediction17.valid(chapter)) {
      indexOk = true;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  check(indexOk && !prediction17.job.urls.empty() &&
            prediction17.job.urls.size() <= policy::kMaxPages,
        "live InManga prediction index");
  bool imageOk = false;
  for (int i = 0; i < 2000; ++i) {
    if (prediction17.job.handle) prediction17.pump(true);
    if (!prediction17.job.images16.empty()) {
      imageOk = true;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  check(imageOk, "live InManga prediction image");
  std::printf("live InManga prediction pages=%lu image_bytes=%lu\n",
              (unsigned long)prediction17.job.urls.size(),
              (unsigned long)prediction17.job.images16.begin()->second.size());
}

static int canvasExpectedWidth(const string&s){
 int expect=0;
 for(size_t i=0;i<s.size();){
  unsigned char c=s[i];
  unsigned int cp=c;i++;
  if(c>=0xC0){cp=(cp&0x1F)<<6|(s[i]&0x3F);i++;}
  expect+=ink::small.advance[ink::glyphIndex(cp)];
 }
 return expect;
}
void canvasUtf8(){
 resetRuntime();
 // Extended glyph table entries for Spanish accents and punctuation.
 check(ink::glyphIndex(0xE1)==95,"glyphIndex e-acute");
 check(ink::glyphIndex(0xE9)==96,"glyphIndex e-acute");
 check(ink::glyphIndex(0xED)==97,"glyphIndex i-acute");
 check(ink::glyphIndex(0xF3)==98,"glyphIndex o-acute");
 check(ink::glyphIndex(0xFA)==99,"glyphIndex u-acute");
 check(ink::glyphIndex(0xFC)==100,"glyphIndex u-diaeresis");
 check(ink::glyphIndex(0xF1)==101,"glyphIndex n-tilde");
 check(ink::glyphIndex(0xC1)==102,"glyphIndex A-acute");
 check(ink::glyphIndex(0xC9)==103,"glyphIndex E-acute");
 check(ink::glyphIndex(0xCD)==104,"glyphIndex I-acute");
 check(ink::glyphIndex(0xD3)==105,"glyphIndex O-acute");
 check(ink::glyphIndex(0xDA)==106,"glyphIndex U-acute");
 check(ink::glyphIndex(0xDC)==107,"glyphIndex U-diaeresis");
 check(ink::glyphIndex(0xD1)==108,"glyphIndex N-tilde");
 check(ink::glyphIndex(0xA1)==109,"glyphIndex inverted exclamation");
 check(ink::glyphIndex(0xBF)==110,"glyphIndex inverted question");
 // "á" is a single codepoint: its advance comes from glyph 95, not from two '?' glyphs.
 check(Canvas::width(string("\xc3\xa1"))==ink::small.advance[95],"width of a-acute");
 // The Spanish label width counts codepoints, not bytes.
 {
  const string es="Autom\u00e1tico espa\u00f1ol";
  const string en="Autom\u00e1tico ingl\u00e9s";
  check(Canvas::width(es)==canvasExpectedWidth(es),"width of Autom\u00e1tico espa\u00f1ol counts codepoints");
  check(Canvas::width(en)==canvasExpectedWidth(en),"width of Autom\u00e1tico ingl\u00e9s counts codepoints");
 }
}

struct RemangaFakeNet {
  std::vector<std::string> urls;
  bool get(const std::string &url, std::string &dest, const std::string & = "",
           std::string * = nullptr, long = 25L, u64 = 0) {
    urls.push_back(url);
    if (url.find("api.remanga.org/api/v2/search/?query=") != std::string::npos) {
      dest = R"JSON({"meta":{"total_items":1,"total_pages":1,"page":1},"results":[{"id":9879,"dir":"berserk-test","main_name":"Берсерк","cover":{"high":"/media/titles/berserk/high.jpg"}}]})JSON";
      return true;
    }
    if (url.find("api.mangalib.me/api/manga?q=") != std::string::npos) {
      dest = R"JSON({"data":[{"id":1,"slug":"berserk-test","name":"Berserk","cover":{"default":"https://cover.cdnlibs.org/c.jpg"}}],"meta":{"current_page":1,"has_next_page":false}})JSON";
      return true;
    }
    if (url.find("api.remanga.org/api/v2/titles/chapters/?branch_id=22") != std::string::npos) {
      if (url.find("page=1") != std::string::npos)
        dest = R"JSON({"next":2,"results":[{"id":102,"chapter":"2","is_paid":true,"is_bought":false},{"id":101,"chapter":"1","is_paid":false}]})JSON";
      else
        dest = R"JSON({"next":null,"results":[{"id":103,"chapter":"3","is_paid":false}]})JSON";
      return true;
    }
    return false;
  }
};
void testRemangaIsolation() {
  const std::string title = R"JSON({"id":9879,"dir":"berserk-test","main_name":"Берсерк","branches":[{"id":22,"count_chapters":2}]})JSON";
  const std::string pages = R"JSON({"id":101,"is_paid":false,"server":{"link":"https://img3.reimg.org/","fallback_link":"https://img3.reimg2.org/"},"pages":[[{"id":2,"link":"https://img3.reimg2.org/images/9879/a/p2.webp"},{"id":1,"link":"https://img3.reimg.org/images/9879/a/p1.webp"}]]})JSON";
  contentLanguage = Lang::Ru;
  check(contentBases() == List({RSITE, MSITE}), "Russian content selects ReManga and MangaLib");
  RemangaFakeNet net;
  std::string finalUrl, rBody, mBody;
  for (const auto &b : contentBases()) {
    std::string body;
    check(searchProvider(net, b, "Берсерк", body, finalUrl, 9, osGetTime() + 9000), "Russian search request");
    if (providerOf(b) == 'R') rBody = body; else mBody = body;
  }
  check(net.urls.size() == 2, "one search request per Russian provider");
  check(net.urls[0].find("https://api.remanga.org/api/v2/search/?query=%D0%91%D0%B5%D1%80%D1%81%D0%B5%D1%80%D0%BA") == 0,
        "encoded ReManga search URL");
  check(net.urls[1].find("https://api.mangalib.me/api/manga?q=%D0%91%D0%B5%D1%80%D1%81%D0%B5%D1%80%D0%BA") == 0,
        "encoded MangaLib search URL");
  for (const auto &u : net.urls)
    check(u.find("mangakatana") == std::string::npos && u.find("mangapill") == std::string::npos &&
          u.find("leercapitulo") == std::string::npos && u.find("inmanga") == std::string::npos,
          "Russian request log has no other-language provider");
  vector<RemangaCard> cards;
  check(remangaParseCards(rBody, cards) && cards.size() == 1 && cards[0].url == RSITE + "/titles/berserk-test",
        "ReManga search fixture parsed");
  vector<MangaLibCard> mlCards;
  check(mangaLibParseCards(mBody, mlCards) && mlCards.size() == 1 &&
        mlCards[0].url == MSITE + "/manga/berserk-test" &&
        mlCards[0].cover == "https://cover.cdnlibs.org/c.jpg", "MangaLib search fixture parsed");
  net.urls.clear();
  auto chapters = fetchChapters(net, cards[0].url, title, osGetTime() + 9000, 9L);
  check(chapters.size() == 2, "free chapters fetched and paid chapter skipped");
  check(chapters[0] == RSITE + "/manga/berserk-test/1-101" &&
        chapters[1] == RSITE + "/manga/berserk-test/3-103", "chapter URLs sorted by number");
  check(net.urls.size() == 2 && net.urls[0].find("branch_id=22") != std::string::npos &&
        net.urls[1].find("page=2") != std::string::npos, "chapter pagination follows next");
  for (const auto &u : net.urls)
    check(u.find("api.remanga.org") != std::string::npos, "chapters use ReManga API only");
  check(validDirect(cards[0].url, {cards[0].url, filename(cards[0].url, chapters[0]), chapters[0]}),
        "ReManga resume URL and filename are valid");
  check(num(chapters[1]) == "3", "ReManga chapter number derived for metadata");
  List urls;
  check(fetchPages(net, chapters[0], pages, osGetTime() + 9000, 9L).size() == 2, "ReManga pages parsed without extra request");
  check(remangaParsePages(pages, urls) && urls.size() == 2 &&
        urls[0] == "https://img3.reimg.org/images/9879/a/p1.webp" &&
        urls[1] == "https://img3.reimg2.org/images/9879/a/p2.webp", "ReManga page links sorted");
  contentLanguage = Lang::En;
  for (const auto &b : contentBases()) check(ProviderAllowed(Lang::En, providerOf(b)) && providerOf(b) != 'R' && providerOf(b) != 'M', "English isolation");
  contentLanguage = Lang::Es;
  for (const auto &b : contentBases()) check(ProviderAllowed(Lang::Es, providerOf(b)) && providerOf(b) != 'R' && providerOf(b) != 'M', "Spanish isolation");
  contentLanguage = Lang::Ru;
}

struct MangaLibFakeNet {
  std::vector<std::string> urls;
  bool get(const std::string &url, std::string &dest, const std::string & = "",
           std::string * = nullptr, long = 25L, u64 = 0) {
    urls.push_back(url);
    if (url.find("api.mangalib.me/api/manga?q=") != std::string::npos) {
      dest = R"JSON({"data":[{"id":4205,"slug":"kuro-no-shoukanshi","name":"Kuro no Shoukanshi","cover":{"default":"https://cover.cdnlibs.org/c.jpg"}}],"meta":{"current_page":1,"has_next_page":false}})JSON";
      return true;
    }
    if (url == MSITE + "/manga/kuro-no-shoukanshi" || url == MAPI + "/api/manga/kuro-no-shoukanshi") {
      dest = R"JSON({"data":{"id":4205,"slug":"kuro-no-shoukanshi","name":"Kuro no Shoukanshi","rus_name":"Чёрный Призыватель","cover":{"default":"https://cover.cdnlibs.org/c.jpg"}}})JSON";
      return true;
    }
    if (url == MAPI + "/api/manga/kuro-no-shoukanshi/chapters") {
      dest = R"JSON({"data":[{"id":9002,"volume":"1","number":"2","branches":[]},{"id":9001,"volume":"1","number":"1","branches":[]},{"id":9003,"volume":"1","number":"3","is_paid":true,"is_bought":false,"branches":[]}]})JSON";
      return true;
    }
    if (url == MSITE + "/manga/kuro-no-shoukanshi/1-1" || url == MAPI + "/api/manga/kuro-no-shoukanshi/chapter?volume=1&number=1") {
      dest = R"JSON({"data":{"id":9001,"volume":"1","number":"1","pages":[{"id":2,"slug":2,"image":"p2.webp","url":"//manga/kuro-no-shoukanshi/chapters/9001/p2.webp"},{"id":1,"slug":1,"image":"p1.webp","url":"//manga/kuro-no-shoukanshi/chapters/9001/p1.webp"}]}})JSON";
      return true;
    }
    return false;
  }
};
void testMangaLibIsolation() {
  contentLanguage = Lang::Ru;
  check(contentBases() == List({RSITE, MSITE}), "Russian content selects ReManga and MangaLib");
  MangaLibFakeNet net;
  std::string body, finalUrl;
  check(searchProvider(net, MSITE, "kuro", body, finalUrl, 9, osGetTime() + 9000), "MangaLib search request");
  check(net.urls.size() == 1 && net.urls[0].find("https://api.mangalib.me/api/manga?q=kuro&page=1") == 0,
        "MangaLib search uses API only");
  vector<MangaLibCard> cards;
  check(mangaLibParseCards(body, cards) && cards.size() == 1 && cards[0].url == MSITE + "/manga/kuro-no-shoukanshi",
        "MangaLib search fixture parsed");
  std::string seriesUrl = cards[0].url, html;
  auto chapters = fetchSeries(net, seriesUrl, html, "");
  check(chapters.size() == 2 && chapters[0] == MSITE + "/manga/kuro-no-shoukanshi/1-1" &&
        chapters[1] == MSITE + "/manga/kuro-no-shoukanshi/1-2", "MangaLib free chapters sorted");
  MangaLibTitleInfo info;
  check(mangaLibParseTitle(html, info) && info.cover == "https://cover.cdnlibs.org/c.jpg",
        "MangaLib title JSON supplies cover");
  check(net.urls.size() == 3 && net.urls.back() == MAPI + "/api/manga/kuro-no-shoukanshi/chapters",
        "chapters use MangaLib API only");
  check(validDirect(cards[0].url, {cards[0].url, filename(cards[0].url, chapters[0]), chapters[0]}),
        "MangaLib resume URL and filename are valid");
  check(mangaLibApiUrl(chapters[0]) == MAPI + "/api/manga/kuro-no-shoukanshi/chapter?volume=1&number=1",
        "MangaLib chapter URL rewrites to API");
  check(num(chapters[1]) == "2", "MangaLib chapter number derived for metadata");
  std::string chapterBody;
  check(net.get(chapters[0], chapterBody, ""), "MangaLib chapter fixture request");
  auto pages = fetchPages(net, chapters[0], chapterBody, osGetTime() + 9000, 9L);
  check(pages.size() == 2 && pages[0] == "https://img3.cdnlibs.org/manga/kuro-no-shoukanshi/chapters/9001/p1.webp" &&
        pages[1] == "https://img3.cdnlibs.org/manga/kuro-no-shoukanshi/chapters/9001/p2.webp",
        "MangaLib pages ordered on image CDN");
  for (const auto &u : net.urls)
    check(u.find("mangakatana") == std::string::npos && u.find("mangapill") == std::string::npos &&
          u.find("leercapitulo") == std::string::npos && u.find("inmanga") == std::string::npos &&
          u.find("remanga") == std::string::npos,
          "MangaLib request log has no other-language provider");
  contentLanguage = Lang::En;
  for (const auto &b : contentBases()) check(providerOf(b) != 'M' && providerOf(b) != 'R', "English excludes MangaLib");
  contentLanguage = Lang::Es;
  for (const auto &b : contentBases()) check(providerOf(b) != 'M' && providerOf(b) != 'R', "Spanish excludes MangaLib");
  contentLanguage = Lang::Ru;
}

struct RecoveryFakeNet {
  std::vector<std::string> urls;
  bool failRSeries = true;
  int pagesM = 2;
  std::string mChapter() const {
    std::string pages;
    for (int i = 1; i <= pagesM; ++i) {
      if (!pages.empty()) pages += ",";
      pages += "{\"id\":" + std::to_string(i) + ",\"slug\":" + std::to_string(i) +
               ",\"image\":\"p" + std::to_string(i) + ".webp\",\"url\":\"//manga/berserk-test/chapters/900/p" +
               std::to_string(i) + ".webp\"}";
    }
    return "{\"data\":{\"id\":900,\"volume\":\"1\",\"number\":\"1\",\"pages\":[" + pages + "]}}";
  }
  bool get(const std::string &url, std::string &dest, const std::string & = "",
           std::string * = nullptr, long = 25L, u64 = 0) {
    urls.push_back(url);
    if (url.find("api.remanga.org/api/v2/search/") != std::string::npos) {
      dest = R"JSON({"meta":{"total_items":1,"total_pages":1,"page":1},"results":[{"id":1,"dir":"berserk-test","main_name":"Berserk","cover":{"high":"/media/x.jpg"}}]})JSON";
      return true;
    }
    if (url.find("api.mangalib.me/api/manga?q=") != std::string::npos) {
      dest = R"JSON({"data":[{"id":1,"slug":"berserk-test","name":"Berserk","cover":{"default":"https://cover.cdnlibs.org/c.jpg"}}],"meta":{"current_page":1,"has_next_page":false}})JSON";
      return true;
    }
    if (url == RSITE + "/titles/berserk-test" || url == RAPI + "/api/v2/titles/berserk-test/") {
      if (failRSeries) return false;
      dest = R"JSON({"id":1,"dir":"berserk-test","branches":[{"id":22,"count_chapters":2}]})JSON";
      return true;
    }
    if (url.find(RAPI + "/api/v2/titles/chapters/?branch_id=22") != std::string::npos) {
      dest = R"JSON({"next":null,"results":[{"id":101,"chapter":"1","is_paid":false},{"id":102,"chapter":"2","is_paid":false}]})JSON";
      return true;
    }
    if (url == RSITE + "/manga/berserk-test/1-101" || url == RAPI + "/api/v2/titles/chapters/101/") return false;
    if (url == MSITE + "/manga/berserk-test" || url == MAPI + "/api/manga/berserk-test") {
      dest = R"JSON({"data":{"id":1,"slug":"berserk-test","name":"Berserk","cover":{"default":"https://cover.cdnlibs.org/c.jpg"}}})JSON";
      return true;
    }
    if (url == MAPI + "/api/manga/berserk-test/chapters") {
      dest = R"JSON({"data":[{"id":900,"volume":"1","number":"1","branches":[]},{"id":901,"volume":"1","number":"2","branches":[]}]})JSON";
      return true;
    }
    if (url == MSITE + "/manga/berserk-test/1-1" || url == MAPI + "/api/manga/berserk-test/chapter?volume=1&number=1") {
      dest = mChapter();
      return true;
    }
    return false;
  }
};
void testRecoveryRu() {
  contentLanguage = Lang::Ru;
  const std::string rParent = RSITE + "/titles/berserk-test";
  const std::string mParent = MSITE + "/manga/berserk-test";
  const std::string rChapter = RSITE + "/manga/berserk-test/1-101";
  const std::string mChapter = MSITE + "/manga/berserk-test/1-1";
  List known = {rParent, mParent};
  check(alternate21(rParent, known) == mParent && alternate21(mParent, known) == rParent,
        "Russian alternates map both directions");
  RecoveryFakeNet net;
  check(discover22(net, rParent, osGetTime() + 9000) == mParent, "ReManga discovers MangaLib by exact slug");
  check(discover22(net, mParent, osGetTime() + 9000) == rParent, "MangaLib discovers ReManga by exact slug");
  net.urls.clear();
  std::string u = rParent, html;
  auto chapters = fetchSeries(net, u, html, "");
  check(!chapters.empty() && u == mParent && providerOf(u) == 'M' && chapters.size() == 2,
        "series load recovers from ReManga failure to MangaLib");
  check(chapters[0] == mChapter, "recovered series uses MangaLib chapter URL");
  Progress12 saved;
  saved.file = "Online - old.cbz";
  saved.page = 1;
  saved.count = 2;
  Repair21 out;
  check(repair21(net, rParent, rChapter, saved, osGetTime() + 9000, known, out, false, true),
        "chapter recovery switches ReManga to MangaLib");
  check(out.parent == mParent && out.chapter == mChapter && out.urls.size() == 2 && out.pos == 0,
        "chapter recovery keeps matching page position");
  net.pagesM = 3;
  Repair21 blocked;
  check(!repair21(net, rParent, rChapter, saved, osGetTime() + 9000, known, blocked, false, false),
        "changed page count rejects automatic recovery without confirmation");
  check(!usableBookmark19(1, 2, 3) && usableBookmark19(1, 2, 2),
        "bookmark guard protects progress when page count changes");
  Repair21 offered;
  check(repair21(net, rParent, rChapter, saved, osGetTime() + 9000, known, offered, false, true),
        "changed page count can restart only with the user prompt path");
  contentLanguage = Lang::Ru;
}

// ---- R08E1 integration scenarios (original grid + unified engine) ----
struct SwitchFakeNet {
  std::vector<std::string> urls;
  std::string html;
  bool get(const std::string &url, std::string &dest, const std::string & = "",
           std::string * = nullptr, long = 25L, u64 = 0) {
    urls.push_back(url);
    if (url == html) return false;
    dest = html;
    return true;
  }
  bool post(const std::string &, const std::string &, std::string &,
            const std::string & = "", std::string * = nullptr, long = 25L, u64 = 0) {
    return false;
  }
};

// Use the production runner and real HTTPS callbacks with a controlled
// fixture URL. Override each easy handle before the first multi_perform.
void testSearchTransportEmpty(){
 resetRuntime();contentLanguage=Lang::En;Network net;net.isolated=true;
 auto run=[&](const char*a,const char*b,const char*expected,size_t failures){
  UnifiedMenuSearch usr;
  check(usr.begin(net,"fictional title"),"fixture search initialized");check(usr.chans.size()==2,"two planned channels");
  for(size_t i=0;i<usr.chans.size();++i){
   const auto url=gBase+"/search-fixture/"+(i?a:b);
   check(usr.chans[i].h&&curl_easy_setopt(usr.chans[i].h,CURLOPT_URL,url.c_str())==CURLE_OK,"redirected to local HTTPS fixture before poll");
  }
  bool finished=false;const auto start=std::chrono::steady_clock::now();
  while(!finished&&std::chrono::steady_clock::now()-start<std::chrono::seconds(10)){
   usr.poll(net,finished);if(!finished)std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  check(finished&&usr.state.Finished()&&usr.state.Entries().empty(),"empty fixture completed");
  const auto&met=usr.state.GetMetrics();
  check(met.providerError.size()==failures,"correct number of failing providers");
  check(!strcmp(suni::EmptySearchKey(2,met.providerError.size(),usr.timedOut),expected),"correct empty search message");
  usr.finishLog();
 };
 run("empty","empty","Sin resultados",0);
 run("failure","failure","Fallaron todas las fuentes.",2);
 run("failure","empty","Sin resultados en fuentes disponibles.",1);
 run("challenge","empty","Sin resultados en fuentes disponibles.",1);
 // A cancelled language generation cannot re-populate the new results.
 UnifiedMenuSearch cancelled;check(cancelled.begin(net,"old content"),"old search created");
 const auto oldgen=cancelled.state.Generation();cancelled.cancel();contentLanguage=Lang::Ru;
 check(!cancelled.active&&cancelled.state.Cancelled()&&cancelled.state.Generation()!=oldgen,"old search cancelled and generation invalidated");
 bool finished=false;check(!cancelled.poll(net,finished)&&!finished,"cancelled runner cannot publish results");
}
void r08e1Switch() {
  std::vector<suni::Item> emptyItems;
  check(!usParse('K',"<html><title>Just a moment...</title><script>cf-chl-xyz</script></html>",K+"/search",emptyItems),"explicit HTTP challenge not falsely classified empty result");
  check(usParse('K',"<html><body>No results found</body></html>",K+"/search",emptyItems)&&emptyItems.empty(),"ordinary empty search still succeeds");

  resetRuntime();
  contentLanguage = Lang::En;
  unifiedAlternates.clear();
  results.clear();
  images.clear();
  coverFallback.clear();
  feed.clear(); feedK.clear(); feedR.clear(); feedM.clear();
  const std::string pURL = P + "/manga/3045/nana";
  const std::string kURL = K + "/manga/nana.6709";
  // One reliable pair exists in memory, and the original provider has a
  // saved chapter progress at chapter 9 plus a cover.
  unifiedAlternates[pURL] = kURL;
  unifiedAlternates[kURL] = pURL;
  images[pURL] = "https://cdn.p/nana.jpg";
  const std::string oldChapter = P + "/chapters/3045-9000/nana-chapter-9";
  save("resume" + idof(pURL), {pURL, "file-ch9", oldChapter});
  session.parent = pURL;
  session.chapters = {P + "/chapters/3045-9000/nana-chapter-1"};
  session.pos = 0;
  session.single = false;
  check(reliableAlternateFor(pURL) == kURL, "visible selector alternative from pair");
  check(reliableAlternateFor(kURL) == pURL, "bidirectional selector alternative");
  SwitchFakeNet net;
  net.html = "<a href='" + K + "/manga/nana.6709/c8'>8</a>"
             "<a href='" + K + "/manga/nana.6709/c9'>9</a>"
             "<a href='" + K + "/manga/nana.6709/c10'>10</a>";
  check(switchSessionProvider(net), "switch provider succeeds");
  check(session.parent == kURL, "chapters now use the alternate provider");
  check(session.chapters.size() == 3, "chapter list updated");
  check(session.pos == 1, "progress chapter 9 preserved by chapter equivalence");
  check(images.count(kURL) && images[kURL] == "https://cdn.p/nana.jpg",
        "cover preserved after switching provider");
  check(images.count(pURL), "original cover kept");
  check(load("resume" + idof(pURL)).size() == 3, "original resume file preserved");
  check(reliableAlternateFor(kURL) == pURL && reliableAlternateFor(pURL) == kURL,
        "both provider references survive after switching");
  check(load("workPref" + sourceKey20(pURL)).front() == kURL,
        "preferred source saved for the work");
  // Settings persistence (altPairs) must reload the pair on a new session.
  persistAlternates();
  unifiedAlternates.clear();
  loadSavedAlternates();
  check(reliableAlternateFor(pURL) == kURL, "pair survives reload from SD");
  // Single-provider work shows no alternative.
  unifiedAlternates.clear();
  const std::string solo = P + "/manga/9999/solo-work";
  check(reliableAlternateFor(solo).empty(), "no selector alternative for single provider");
  // Same-language isolation: a russian pair is never returned for english.
  unifiedAlternates[RSITE + "/titles/berserk"] = MSITE + "/manga/berserk";
  unifiedAlternates[MSITE + "/manga/berserk"] = RSITE + "/titles/berserk";
  check(reliableAlternateFor(solo).empty(), "no cross-language alternative");
}

void r08e1Live() {
  resetRuntime();
  contentLanguage = Lang::En;
  Network net;
  const char *queries[] = {"NANA", "Chainsaw Man", "Berserk"};
  int bothProviders = 0, bothMerged = 0;
  for (const char *q : queries) {
    UnifiedMenuSearch usr;
    check(usr.begin(net, q), "live unified search start");
    u64 start = osGetTime();
    bool done = false;
    while (!done && osGetTime() - start < 16000) {
      bool fin = false;
      usr.poll(net, fin);
      if (fin) { done = true; break; }
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(done, "live unified search finished");
    const auto &entries = usr.state.Entries();
    const auto &m = usr.state.GetMetrics();
    int merged = 0, withCover = 0, kCovers = 0, pCovers = 0;
    std::set<char> provs;
    for (const auto &e : entries) {
      if (e.refs.size() > 1) ++merged;
      if (!e.cover.empty()) ++withCover;
      for (const auto &r : e.refs) provs.insert(r.first);
      for (const auto &it : e.items) {
        if (it.cover.empty()) continue;
        if (it.provider == 'K') ++kCovers;
        if (it.provider == 'P') ++pCovers;
      }
    }
    const bool haveBoth = m.providerCount.count('K') && m.providerCount.at('K') > 0 &&
                          m.providerCount.count('P') && m.providerCount.at('P') > 0;
    if (haveBoth) {
      ++bothProviders;
      if (merged > 0) ++bothMerged;
    }
    std::printf("  k_items=%d p_items=%d k_covers=%d p_covers=%d\n",
                m.providerCount.count('K') ? m.providerCount.at('K') : 0,
                m.providerCount.count('P') ? m.providerCount.at('P') : 0,
                kCovers, pCovers);
    std::printf("R08E1_LIVE query=%s entries=%zu merged=%d covers=%d providers=", q,
                entries.size(), merged, withCover);
    for (char c : provs) std::printf("%c", c);
    std::printf(" provider_results=%d rejected=%d\n", m.providerResults, m.rejected);
    for (const auto &kv : m.providerMs) std::printf("  ms %c=%ld\n", kv.first, kv.second);
    for (const auto &kv : m.providerError) std::printf("  error %c=%s\n", kv.first, kv.second.c_str());
    for (const auto &kv : m.rejectReasons) std::printf("  reject %s=%d\n", kv.first.c_str(), kv.second);
    for (const auto &e : entries)
      if (!e.cover.empty()) std::printf("  cover %s -> %s\n", e.title.c_str(), e.cover.c_str());
    check(!entries.empty(), "live results not empty");
    check(provs.count('R') == 0 && provs.count('M') == 0 && provs.count('L') == 0 &&
              provs.count('I') == 0,
          "live search only queries english providers");
    check(withCover >= 1, "cover URL parsed from real response");
    std::vector<std::string> grid;
    map<string, string> alts, covers, fb;
    int sel = 0;
    string anchor;
    suni::SyncGridView(usr.state, grid, alts, covers, fb, sel, anchor);
    check(grid.size() == entries.size(), "grid receives every unified entry");
    for (const auto &kv : alts)
      check(alts.count(kv.second) && alts[kv.second] == kv.first,
            "both provider references reach the grid model");
    // MangaKatana throttles rapid consecutive searches; space live probes.
    std::this_thread::sleep_for(std::chrono::milliseconds(1200));
  }
  check(bothProviders >= 1 && bothMerged >= 1,
        "with both providers responding at least one reliable work merged");
}

int main(int argc, char **argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: flow <scenario>\n");
    return 2;
  }
  gBase = envOrDie("AUDIT23_BASE");
  gJpegPath = envOrDie("AUDIT23_JPEG");
  gStatsPath = envOrDie("AUDIT23_STATS");
  const std::string scenario = argv[1];
  if(scenario=="repeat06")repeat06();
  else if(scenario=="repair21")repairCase21();
  else if(scenario=="restart21")transferRestart21();
  else if(scenario=="menu_fast")menuRoundTrip20(true);
  else if(scenario=="menu_idle")menuRoundTrip20(false);
  else if(scenario=="menu_limits")limits20();
  else if(scenario=="deadline")deadline20();
  else if(scenario=="stall20")stalledSession20();
  else if(scenario=="three_changed"||scenario=="partialindex-trickle"||scenario=="abandoned"||scenario=="retryonce")
    revisionCase(scenario);
  else if (scenario == "saved_reused_index")
    testSavedPageAndReusedIndex();
  else if (scenario == "prediction_finished")
    testPredictionFinishedReused();
  else if (scenario == "prediction_inflight")
    testPredictionInflightAdopted();
  else if (scenario == "encoded_inflight")
    testPredictionInflightAdopted(true);
  else if (scenario == "index_inflight")
    testIndexInflightSlow();
  else if (scenario == "cancel_index_wait")
    testCancelDuringIndexWait();
  else if (scenario == "late_timeout")
    testLateResponseTimeoutFallback();
  else if (scenario == "errors_malformed")
    testNetworkErrorsAndMalformed();
  else if (scenario == "slow_interrupt_cancel")
    testSlowInterruptedCancelled();
  else if (scenario == "main_reader_cancel")
    testMainReaderCancel();
  else if (scenario == "old_cache_limit")
    testOldCacheLimit();
  else if (scenario == "low_heap_receive")
    testLowHeapReceive();
  else if (scenario == "encoded_cache_view")
    testEncodedCacheView();
  else if (scenario == "rapid_pages_selection")
    testRapidPagesAndSelection();
  else if (scenario == "splash_apt_exit")
    testSplashAptExit();
  else if (scenario == "online_transition_rollback")
    testOnlineTransitionRollback();
  else if (scenario == "neighbor_apt_exit")
    testNeighborAptExit();
  else if (scenario == "chapters_local")
    testBidirectionalChaptersAndLocal();
  else if (scenario == "menu_apt_exit")
    testMenuAptExit();
  else if (scenario == "download_ui_apt_exit")
    testDownloadUiAptExit();
  else if (scenario == "queue_apt_exit")
    testQueueAptExit();
  else if (scenario == "queue_recovery")
    testQueueRecovery03();
  else if (scenario == "source_report_privacy")
    testSourceReportPrivacy();
  else if (scenario == "progress_read_guard")
    testProgressReadGuard15();
  else if (scenario == "progress_chapter_tie")
    testProgressChapterTie();
  else if (scenario == "progress_conflict_write")
    testProgressConflictWrite();
  else if (scenario == "shared_stamp_recovery")
    testSharedStampRecovery();
  else if (scenario == "chapter_catalog_cache_guard")
    testChapterCatalogCacheGuard();
  else if (scenario == "startup_ref_read_budget")
    testStartupRefReadBudget();
  else if (scenario == "legacy_list_guard")
    testLegacyListGuard();
  else if (scenario == "download_identity_repair")
    testDownloadIdentityRepair();
  else if (scenario == "ref_marker_guard")
    testRefMarkerGuard();
  else if (scenario == "resume_marker_guard")
    testResumeMarkerGuard();
  else if (scenario == "page_marker_guard")
    testPageMarkerGuard();
  else if (scenario == "shutdown_displayed_progress")
    testShutdownDisplayedProgress();
  else if (scenario == "displayed_chapter_identity")
    testDisplayedChapterIdentity();
  else if (scenario == "presented_progress")
    testPresentedProgress();
  else if (scenario == "progress_retry_guard")
    testProgressRetry15();
  else if (scenario == "library_read_guard")
    testLibraryReadGuard15();
  else if (scenario == "alternate_read_guard")
    testAlternateReadGuard03();
  else if (scenario == "alternate_batch")
    testAlternateBatch03();
  else if (scenario == "memory_covers")
    testMemoryPressureAndCovers();
  else if (scenario == "remanga")
    testRemangaIsolation();
  else if (scenario == "mangalib")
    testMangaLibIsolation();
  else if (scenario == "recovery_ru")
    testRecoveryRu();
  else if (scenario == "reopen_write")
    testReopenWrite();
  else if (scenario == "reopen_read")
    testReopenRead();
  else if (scenario == "prediction_seed_heap")
    testPredictionSeedHeap();
  else if (scenario == "owned_page_index")
    testOwnedPageIndex();
  else if (scenario == "online_page_identity")
    testOnlinePageIdentity();
  else if (scenario == "online_prepare_heap_guard")
    testOnlinePrepareHeapGuard();
  else if (scenario == "online_index_heap_guard")
    testOnlineIndexHeapGuard();
  else if (scenario == "page_index_directory_compat")
    testPageIndexDirectoryCompatibility();
  else if (scenario == "page_index_strict_guard")
    testPageIndexStrictGuard();
  else if (scenario == "disk_index")
    testDiskIndex();
  else if (scenario == "probeL_slow")
    probeLeerCapituloSlow();
  else if (scenario == "openInMangaSeries")
    openInMangaSeries();
  else if (scenario == "probeInMangaSlow")
    probeInMangaSlow();
  else if (scenario == "canvas_utf8")
    canvasUtf8();
  else if (scenario == "live_sources")
    liveSources();
  else if (scenario == "http_tls_reuse")
    testHttpTlsReuse();
  else if (scenario == "live_inmanga_prediction")
    liveInmangaPrediction();
  else if (scenario == "search_transport_empty")
    testSearchTransportEmpty();
  else if (scenario == "r08e1_switch")
    r08e1Switch();
  else if (scenario == "r08e1_live")
    r08e1Live();
  else {
    std::fprintf(stderr, "unknown scenario %s\n", scenario.c_str());
    return 2;
  }
  MangaStop15();
  std::printf("PASS audit23 %s\n", scenario.c_str());
  return 0;
}
