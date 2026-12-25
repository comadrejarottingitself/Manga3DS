// R08F-FINAL F3/F4/F5 integration test using the real source/manga.cpp.
// Covers: unchanged progress skip, changed progress persistence, deferred
// return job drain/logs, atomicReplace failure injection (never losing both
// copies), and deferred page-index cache write + coalescing + restore.
#include "../../source/manga.cpp"
#include "formats/cbz/cbz_state.h"
#include "formats/common/format_limits.h"
#include "formats/common/image_buffer.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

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

namespace {
std::string slurp(const std::string &p) {
  std::ifstream in(p, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
}
void spit(const std::string &p, const std::string &s) {
  std::ofstream out(p, std::ios::binary | std::ios::trunc);
  out.write(s.data(), (std::streamsize)s.size());
}
void mkdirp(const std::string &p) { mkdir(p.c_str(), 0777); }
int countOccurrences(const std::string &text, const std::string &needle) {
  int n = 0;
  for (size_t at = 0; (at = text.find(needle, at)) != std::string::npos;
       at += needle.size())
    ++n;
  return n;
}
}  // namespace

int main() {
  const std::string base = paths::GetSdmcBase();
  mkdirp(base);
  audit19::begin("final_progress");

  const std::string parent = "https://mangapill.com/manga/1/chainsaw-man";
  const std::string chapter =
      "https://mangapill.com/chapters/1-10/chainsaw-man-chapter-10";
  const std::string progressFile = progressPath();

  // F3: first write persists; identical retry does not rewrite or advance stamp.
  assert(recordLogical(parent, chapter, 13, 57, "bookmark"));
  const std::string text1 = slurp(progressFile);
  assert(!text1.empty());
  const unsigned long long clock1 = sharedProgClock;
  const unsigned long long stamp1 = sharedProgCache[0].stamp;
  assert(recordLogical(parent, chapter, 13, 57, "bookmark"));
  assert(sharedProgClock == clock1);
  assert(slurp(progressFile) == text1);
  assert(sharedProgCache[0].stamp == stamp1);

  // Evidence is part of the serialized semantic record: a change must write.
  assert(recordLogical(parent, chapter, 13, 57, "return"));
  assert(sharedProgClock > clock1);
  const std::string text2 = slurp(progressFile);
  assert(text2 != text1);

  // Page change must persist and advance the stamp.
  assert(recordLogical(parent, chapter, 14, 57, "bookmark"));
  const std::string text3 = slurp(progressFile);
  assert(text3 != text2);
  assert(sharedProgCache[0].page == 14);
  const unsigned long long stamp3 = sharedProgCache[0].stamp;

  // Match the return evidence first, then test an unchanged return (M/L).
  assert(recordLogical(parent, chapter, 14, 57, "return"));
  // F4: unchanged return (M/L) must skip bookmark and progress writes.
  const std::string onlineFile = "Online - " + filename(parent, chapter);
  const std::string key = "page" + idof(onlineFile);
  const List savedMark = {onlineFile, "14", "57", std::to_string(progressNow())};
  assert(save(key, savedMark));
  pendingLogParent21 = parent;
  pendingLogChapter21 = chapter;
  pendingLogPage21 = 14;
  pendingLogCount21 = 57;
  pendingKey05 = key;
  pendingMark05 = savedMark;
  const std::string progressBefore = slurp(progressFile);
  const std::string markBefore = slurp(path(key));
  const unsigned long long clockBefore = sharedProgClock;
  deferReturnPersist15();
  assert(!pendingReturn15.active);
  assert(sharedProgClock == clockBefore);
  assert(slurp(progressFile) == progressBefore);
  assert(slurp(path(key)) == markBefore);
  assert(pendingKey05.empty());

  // F4: changed return (K) is enqueued, drains, logs and updates RAM caches.
  const List newMark = {onlineFile, "15", "57", std::to_string(progressNow())};
  pendingLogPage21 = 15;
  pendingKey05 = key;
  pendingMark05 = newMark;
  // F4 contract: the return callback only prepares RAM snapshots and enqueues
  // to the worker; it must not perform the SD write on the UI thread. The
  // margin is generous because host I/O is fast; a synchronous 2 x atomicReplace
  // path on a large progress file would still not be bounded by this alone, so
  // the worker thread test and static contract independently verify deferral.
  const auto t0 = osGetTime();
  deferReturnPersist15();
  const auto deferMs = osGetTime() - t0;
  assert(deferMs < 1000);
  if (pendingReturn15.active) persistDrainAllMain(false);
  else persistPollMain();
  assert(!pendingReturn15.active);
  assert(slurp(path(key)).find("\n15\n") != std::string::npos);
  assert(sharedProgCache[0].page == 15);
  assert(sharedProgCache[0].stamp > stamp3);
  assert(pendingKey05.empty());
  assert(load(key).size() >= 2 && load(key)[1] == "15");

  // Restart simulation: progressV2 recovery restores the new page.
  const std::string persisted = slurp(progressFile);
  sharedProgLoaded = false;
  sharedProgCache.clear();
  sharedProgLastText.clear();
  loadSharedProgress();
  prog::Lookup sh = lookupShared(parent, chapter);
  assert(sh.found && sh.rec.page == 15);

  // F4 failure injection on the real atomicReplace: a failed temp or backup
  // write keeps the primary intact; a failed replace keeps .old valid.
  {
    const std::string f = path("atomic_test");
    const std::string good = "hello\n";
    assert(atomicReplace(f, good));
    const std::string tmp = f + ".new";
    assert(mkdir(tmp.c_str(), 0777) == 0);
    assert(!atomicReplace(f, "never\n"));
    rmdir(tmp.c_str());
    assert(slurp(f) == good);
    const std::string otmp = f + ".old.new";
    assert(mkdir(otmp.c_str(), 0777) == 0);
    assert(!atomicReplace(f, "second\n"));
    rmdir(otmp.c_str());
    assert(slurp(f) == good);
    assert(!atomicReplace(f, "third\n") || slurp(f + ".old") == good);
    // Power-cut style: corrupt primary recovers from .old.
    spit(f, "");
    spit(f + ".old", good);
    std::string raw;
    assert(readAllText(f, raw) && raw.empty());
    assert(readAllText(f + ".old", raw) && raw == good);
  }
  // Corrupt/empty progressV2 primary recovers from progressV2.old.
  {
    spit(progressFile, "");
    spit(progressFile + ".old", persisted);
    sharedProgLoaded = false;
    sharedProgCache.clear();
    sharedProgLastText.clear();
    loadSharedProgress();
    assert(!sharedProgCache.empty());
    assert(lookupShared(parent, chapter).found);
  }

  // F5: deferred page-index cache write, coalescing and disk-identical skip.
  const std::string idxKey = parent + "\n" + chapter;
  List urls1 = {"https://mangapill.com/a/1.jpg", "https://mangapill.com/a/2.jpg"};
  List urls2 = {"https://mangapill.com/b/1.jpg", "https://mangapill.com/b/2.jpg",
                "https://mangapill.com/b/3.jpg"};
  persistEnqueueIndex15(idxKey, parent, chapter, urls1);
  persistEnqueueIndex15(idxKey, parent, chapter, urls2);
  persistDrainAllMain(false);
  assert(pageIndexPersisted05 == idxKey);
  List disk;
  assert(loadPageIndex05(parent, chapter, disk));
  assert(disk == urls2);
  assert(samePageIndexOnDisk05(parent, chapter, urls2));
  assert(!samePageIndexOnDisk05(parent, chapter, urls1));

  audit19::flushAll();
  const std::string httpLog = slurp(base + "/r07_http.log");
  assert(httpLog.find("skipped=unchanged save_ms=0") != std::string::npos);
  assert(httpLog.find("progress_save retry") == std::string::npos);
  assert(countOccurrences(httpLog, "progress_save work=") >= 3);
  assert(httpLog.find("why=return persisted=1") != std::string::npos);

  persistShutdownMain();
  persistShutdownMain();  // idempotent
  audit19::flushAll();
  std::printf("PASS R08F-FINAL F3/F4/F5 progress/persistence/index integration\n");
  return 0;
}
