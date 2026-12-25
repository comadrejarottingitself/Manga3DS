// R08F-FINAL F2 telemetry test using the real source/manga.cpp Adjacent15.
// A dropped prediction request must count as req+1/cancel+1/fail+0, and a
// completed request must count once (no double count after cleanup).
#include "../../source/manga.cpp"
#include "formats/cbz/cbz_state.h"
#include "formats/common/format_limits.h"
#include "formats/common/image_buffer.h"
#include <manga_net_metrics.h>

#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

CbzArchiveReader::CbzArchiveReader() : archive_(nullptr) {}
CbzArchiveReader::~CbzArchiveReader() {}
namespace battery_utils {
bool ReadBatteryState(u8 *, bool *, bool *) { return false; }
}
fixed_layout_gpu::TextureCache::~TextureCache() {}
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

using namespace m3;

int main() {
  audit19::begin("final_telemetry");
  manga_net::Reset();
  manga_net::ReadDelta();

  // 1. Drop a prediction before CURLMSG_DONE: req=1, cancel=1, fail=0.
  {
    Adjacent15 job;
    job.start("https://127.0.0.1:9/img/never.jpg", true);
    assert(job.handle != nullptr && job.inFlight && !job.recorded);
    job.cancelRequest(false);
    const manga_net::Snapshot d = manga_net::ReadDelta();
    assert(d.requests == 1);
    assert(d.cancels == 1);
    assert(d.failures == 0);
    job.clear();
    const manga_net::Snapshot d2 = manga_net::ReadDelta();
    assert(d2.requests == 0 && d2.cancels == 0 && d2.failures == 0);
  }
  std::printf("PASS F2 dropped prediction recorded as cancellation (req=1 cancel=1 fail=0)\n");

  // 2. Completed prediction is recorded exactly once, even after cleanup.
  const char *baseEnv = std::getenv("FINAL_BASE");
  if (baseEnv && *baseEnv) {
    Adjacent15 job;
    job.start(std::string(baseEnv) + "/warm", true);
    std::string url, html;
    bool done = false;
    for (int i = 0; i < 500 && !done; ++i) {
      done = job.poll(url, html);
      if (!done) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    assert(done);
    assert(job.handle == nullptr);  // poll() cleaned up via cancelRequest(true)
    const manga_net::Snapshot d = manga_net::ReadDelta();
    assert(d.requests == 1);
    assert(d.cancels == 0);
    assert(d.failures == 0);
    job.clear();
    const manga_net::Snapshot d2 = manga_net::ReadDelta();
    assert(d2.requests == 0);
    std::printf("PASS F2 completed prediction recorded once (req=1 cancel=0 fail=0)\n");
  } else {
    std::printf("SKIP F2 completed-prediction server part (FINAL_BASE not set)\n");
  }

  audit19::flushAll();
  std::printf("PASS R08F-FINAL F2 prediction cancellation telemetry\n");
  return 0;
}
