#include "formats/cbz/cbz_archive.h"
#include "manga_online.h"
#include "minizip/unzip.h"
#include "shared/network_buffer_guard.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

// Exercise actual CBZ virtual adapter status without external network.
namespace manga_online {
bool IsVirtual(const std::string&p){return p.compare(0,14,"manga-online:/")==0;}
bool Index(const std::string&p,std::vector<CbzPageEntry>*,bool*memoryFailure){if(memoryFailure)*memoryFailure=p=="manga-online:/memory";return false;}
bool Read(const CbzPageEntry&,std::vector<unsigned char>*,size_t,const std::atomic<bool>*,Connection*){return false;}
}

static int read_calls = 0;
static unsigned int read_limit = 0;
static bool fail_reads = false;
static int archive_opens = 0;
#if defined(MANGA_NETWORK_BUFFER_TEST)
static int metadata_calls=0, pressure_at=0;
static uint64_t pressure_available=0;
#endif
extern "C" int CountedUnzGetCurrentFileInfo(unzFile f, unz_file_info*fi, char*name,uLong nameSize,void*extra,uLong extraSize,char*comment,uLong commentSize) {
#if defined(MANGA_NETWORK_BUFFER_TEST)
  if (name && ++metadata_calls==pressure_at)
    network_buffer_guard::TestAvailableBytes().store(pressure_available);
#endif
  return unzGetCurrentFileInfo(f,fi,name,nameSize,extra,extraSize,comment,commentSize);
}
extern "C" unzFile CountedUnzOpen2(const char *path, zlib_filefunc_def *def) {
  ++archive_opens;
  return unzOpen2(path, def);
}
extern "C" int CountedUnzReadCurrentFile(unzFile file, void *buffer, unsigned int size) {
  ++read_calls;
  if (fail_reads) return UNZ_ERRNO;
  if (read_limit && size > read_limit) size = read_limit;
  return unzReadCurrentFile(file, buffer, size);
}

namespace {

[[noreturn]] void Fail(const std::string &message) {
  fprintf(stderr, "%s\n", message.c_str());
  std::exit(1);
}

void ExpectTrue(const char *label, bool value) {
  if (!value)
    Fail(std::string(label) + ": expected true");
}

void ExpectEq(const char *label, const std::string &actual,
              const std::string &expected) {
  if (actual != expected)
    Fail(std::string(label) + ": expected '" + expected + "'");
}

void ExpectEqInt(const char *label, int actual, int expected) {
  if (actual != expected)
    Fail(std::string(label) + ": expected integer equality");
}

} // namespace

int main() {
  const char *archive = std::getenv("TEST_CBZ_ARCHIVE_PATH");
  ExpectTrue("fixture path", archive != NULL);
  {
    CbzArchiveReader virtualReader;std::vector<CbzPageEntry> rows;
    ExpectTrue("virtual heap failure",!virtualReader.Index("manga-online:/memory",&rows)&&rows.empty()&&virtualReader.IndexMemoryFailure());
    ExpectTrue("virtual memory diagnostic",std::string(GetLastCbzArchiveError()).find("memory")!=std::string::npos);
    ExpectTrue("invalid virtual identity is not memory",!virtualReader.Index("manga-online:/invalid",&rows)&&!virtualReader.IndexMemoryFailure());
    ExpectTrue("invalid virtual diagnostic",std::string(GetLastCbzArchiveError()).find("invalid")!=std::string::npos);
  }
  const char *expected[] = {
      "001-cover.jpg", "002-page.PNG",
      "Chapter 2/2.png", "Chapter 2/02.png", "Chapter 2/10.png",
      "Chapter 02/1.png", "Chapter 5/1.png", "Chapter 10/1.png",
      "Volume 1/Chapter 2/1.png", "Volume 1/Chapter 10/1.png",
      "Volume 2/1.png", "folder/../010-last.JPEG", "nested/003-middle.jpg",
      "number9.png", "number10.png", "number999999999999999999999.png",
      "number1000000000000000000000.png", "zero0.png", "zero00.png"};

  std::vector<CbzPageEntry> entries;
  ExpectTrue("index archive", IndexCbzArchiveEntries(archive, &entries));
  ExpectEqInt("entry count", (int)entries.size(),
              (int)(sizeof(expected) / sizeof(expected[0])));
  CbzArchiveReader reader;
  for (size_t i = 0; i < entries.size(); i++) {
    ExpectEq("natural page order", entries[i].normalized_path, expected[i]);
    std::vector<unsigned char> bytes;
    ExpectTrue("read sorted entry by ZIP offset",
               ReadCbzArchiveEntryBytes(archive, entries[i], &bytes, 1024));
    ExpectEq("sorted entry payload", std::string(bytes.begin(), bytes.end()),
             expected[i]);
    ExpectTrue("read with retained archive",
               reader.Read(archive, entries[i], &bytes, 1024));
    ExpectEq("retained archive payload", std::string(bytes.begin(), bytes.end()),
             expected[i]);
    CbzPageEntry by_name = entries[i];
    by_name.offset = 0;
    ExpectTrue("read sorted entry by name",
               ReadCbzArchiveEntryBytes(archive, by_name, &bytes, 1024));
    ExpectEq("name lookup payload", std::string(bytes.begin(), bytes.end()),
             expected[i]);
  }

  std::vector<unsigned char> bytes;
  reader.Close();
  reader.Close();
  ExpectTrue("reopen after explicit close", reader.Read(archive, entries[0], &bytes, 1024));
  ExpectTrue("accept exact byte limit", reader.Read(archive, entries[0], &bytes, std::string(expected[0]).size()));
  ExpectTrue("reject oversized entry", !reader.Read(archive, entries[0], &bytes, std::string(expected[0]).size() - 1));
  ExpectTrue("oversized read clears previous bytes", bytes.empty());
  ExpectTrue("recover after read error", reader.Read(archive, entries[0], &bytes, 1024));
  ExpectTrue("reject missing archive", !reader.Read(std::string(archive) + ".missing", entries[0], &bytes, 1024));
  ExpectTrue("recover after switching path", reader.Read(archive, entries[0], &bytes, 1024));
  ExpectEq("reopened payload", std::string(bytes.begin(), bytes.end()), expected[0]);

  CbzPageEntry missing = entries[0];
  missing.path = "absent.png";
  missing.offset = 0;
  ExpectTrue("missing member rejected", !reader.Read(archive, missing, &bytes, 1024));
  ExpectTrue("missing member clears previous bytes", bytes.empty());
  ExpectTrue("missing member supplies error", GetLastCbzArchiveError()[0] != '\0');
  ExpectTrue("valid member after locate failure", reader.Read(archive, entries[0], &bytes, 1024));
  ExpectTrue("successful read clears stale error", GetLastCbzArchiveError()[0] == '\0');

  // A sized image read should not bounce through hundreds of small copies.
  CbzPageEntry large;
  large.path = "notes.txt";
  read_calls = 0;
  ExpectTrue("read large sized entry", reader.Read(archive, large, &bytes, 1024 * 1024));
  ExpectEqInt("large payload size", (int)bytes.size(), 256 * 1024);
  ExpectTrue("sized read uses bounded inflate calls", read_calls <= 3);
  for (size_t i = 0; i < bytes.size(); ++i)
    ExpectEqInt("large payload bytes", bytes[i], (int)(i % 251));
  read_limit = 7;
  ExpectTrue("partial reads still assemble the whole entry", reader.Read(archive, entries[0], &bytes, 1024));
  ExpectEq("partial read payload", std::string(bytes.begin(), bytes.end()), expected[0]);
  read_limit = 0;
  fail_reads = true;
  ExpectTrue("inflate failures are rejected", !reader.Read(archive, entries[0], &bytes, 1024));
  ExpectTrue("inflate failure clears output", bytes.empty());
  fail_reads = false;
  ExpectTrue("reader recovers after inflate failure", reader.Read(archive, entries[0], &bytes, 1024));
  CbzPageEntry staleSize=entries[0];staleSize.uncompressed_size+=5;
  ExpectTrue("stale index size recovers by locating actual entry",reader.Read(archive,staleSize,&bytes,1024));
  ExpectEq("stale size recovered payload",std::string(bytes.begin(),bytes.end()),expected[0]);
  ExpectTrue("fixture has two equal-size distinct members",entries[3].uncompressed_size==entries[4].uncompressed_size && entries[3].offset!=entries[4].offset);
  CbzPageEntry staleOffset=entries[3];staleOffset.offset=entries[4].offset;
  ExpectTrue("stale equal-size offset resolves by exact member name",reader.Read(archive,staleOffset,&bytes,1024));
  ExpectEq("stale offset cannot return wrong page",std::string(bytes.begin(),bytes.end()),expected[3]);
  const std::string caseArchive=std::string(archive)+".case";
  CbzPageEntry lower;lower.path="001.jpg";
  ExpectTrue("exact case preferred over legacy folded name",reader.Read(caseArchive,lower,&bytes,1024));
  ExpectEq("case-distinct ZIP member remains correct",std::string(bytes.begin(),bytes.end()),"lower");

  std::vector<CbzPageEntry> crcEntries;
  const std::string crcArchive=std::string(archive)+".crc";
  ExpectTrue("CRC fixture index usable",IndexCbzArchiveEntries(crcArchive,&crcEntries)&&crcEntries.size()==1);
  read_calls = 0;
  ExpectTrue("corrupt payload CRC rejected",!reader.Read(crcArchive,crcEntries[0],&bytes,1024)&&bytes.empty());
  fprintf(stdout,"CRC exact member read calls=%d\n",read_calls);
  ExpectEqInt("permanent CRC does not inflate twice",read_calls,2);
  ExpectTrue("CRC failure recorded",std::string(GetLastCbzArchiveError()).find("CRC")!=std::string::npos);
  ExpectTrue("valid archive opens after CRC failure",reader.Read(archive,entries[0],&bytes,1024));
#if defined(MANGA_NETWORK_BUFFER_TEST)
  auto &available=network_buffer_guard::TestAvailableBytes();std::vector<unsigned char> fresh;
  available.store(network_buffer_guard::kSpareHeapBytes);
  ExpectTrue("low heap declines sized ZIP growth",!reader.Read(archive,large,&fresh,1024*1024)&&fresh.empty());
  ExpectTrue("memory error recorded",std::string(GetLastCbzArchiveError()).find("buffer unavailable")!=std::string::npos);
  available.store(UINT64_MAX);
  ExpectTrue("ZIP reading recovers after memory released",reader.Read(archive,large,&fresh,1024*1024));
#endif


  const char *invalid_archive = std::getenv("TEST_CBZ_INVALID_PATH");
  ExpectTrue("invalid archive fixture supplied", invalid_archive != NULL);
  ExpectTrue("reject actual non-ZIP file", !IndexCbzArchiveEntries(invalid_archive, &entries));
  ExpectTrue("failed archive index clears stale entries", entries.empty());
  ExpectTrue("reindex valid archive after error", IndexCbzArchiveEntries(archive, &entries));

  std::vector<CbzComicInfoBookmark> bookmarks;
  ExpectTrue("read ComicInfo bookmarks", ReadComicInfoBookmarks(archive, &bookmarks));
  ExpectEqInt("bookmark count", (int)bookmarks.size(), 2);
  ExpectEq("cover bookmark", entries[bookmarks[0].image_index].normalized_path,
           "001-cover.jpg");
  ExpectEq("chapter bookmark", entries[bookmarks[1].image_index].normalized_path,
           "Chapter 5/1.png");
  ExpectEq("chapter title", bookmarks[1].title, "Chapter five");
  reader.Close();
  archive_opens = 0;
  ExpectTrue("index pages and ComicInfo with one retained archive",
             reader.Index(archive, &entries, &bookmarks));
  ExpectEqInt("combined index retains bookmarks", (int)bookmarks.size(), 2);
  ExpectEq("combined index preserves chapter title", bookmarks[1].title, "Chapter five");
  CbzArchiveReader transferred;
  transferred.Swap(reader);
  ExpectTrue("read after ownership transfer", transferred.Read(archive, entries[0], &bytes, 1024));
  ExpectEq("transferred archive payload", std::string(bytes.begin(), bytes.end()), expected[0]);
  ExpectEqInt("index and first page open the archive once", archive_opens, 1);
  transferred.Close();
  ExpectTrue("failed combined index clears pages", !reader.Index(invalid_archive, &entries, &bookmarks));
  ExpectTrue("failed combined index clears outputs", entries.empty() && bookmarks.empty());
  ExpectTrue("bad archive has no bookmarks", !ReadComicInfoBookmarks(invalid_archive, &bookmarks));
  ExpectTrue("bad archive clears previous bookmarks", bookmarks.empty());
  for (const char *suffix : {".metaxml", ".metacrc"}) {
    const std::string file=std::string(archive)+suffix;
    ExpectTrue("damaged optional metadata does not prevent page index",reader.Index(file,&entries,&bookmarks)&&entries.size()==3&&!reader.IndexMemoryFailure());
    ExpectTrue("damaged XML or CRC does not publish partial markers",bookmarks.empty()&&!ReadComicInfoBookmarks(file,&bookmarks)&&bookmarks.empty());
    ExpectTrue("first image still readable after metadata failure",reader.Read(file,entries[0],&bytes,1024));
  }

  for (const char* suffix : {".entries", ".pages", ".names", ".long"}) {
    ExpectTrue("recover normal archive before malformed index", reader.Index(archive, &entries, &bookmarks));
    ExpectTrue("oversized or invalid ZIP index rejected", !reader.Index(std::string(archive)+suffix, &entries, &bookmarks));
    ExpectTrue("reject clears outputs and reports error", entries.empty() && bookmarks.empty() && GetLastCbzArchiveError()[0]);
    ExpectTrue("oversized index releases retained memory", entries.capacity()==0 && bookmarks.capacity()==0);
  }
  ExpectTrue("recover valid archive after limits", reader.Index(archive, &entries, &bookmarks));
#if defined(MANGA_NETWORK_BUFFER_TEST)
  {
    auto &budget = network_buffer_guard::TestAvailableBytes();
    CbzArchiveReader constrained;
    std::vector<CbzPageEntry> rows;
    std::vector<CbzComicInfoBookmark> marks;
    ExpectTrue("initial index before pressure",constrained.Index(archive,&rows,&marks));
    ExpectEqInt("initial page count",(int)rows.size(),19);
    // Path capacity may already exist; the first name preflight must still decline.
    budget.store(network_buffer_guard::kSpareHeapBytes);
    ExpectTrue("local low heap index rejected",!constrained.Index(archive,&rows,&marks));
    ExpectTrue("low heap outputs released and memory classified",rows.empty()&&marks.empty()&&rows.capacity()==0&&marks.capacity()==0&&constrained.IndexMemoryFailure());
    ExpectTrue("local memory diagnostic",std::string(GetLastCbzArchiveError()).find("memory unavailable")!=std::string::npos);
    budget.store(UINT64_MAX);
    ExpectTrue("retry exact index",constrained.Index(archive,&rows,&marks)&&rows.size()==19&&marks.size()==2&&!constrained.IndexMemoryFailure());
    // New reader with empty vectors; fail vector growth after four pages.
    CbzArchiveReader growing;std::vector<CbzPageEntry> partial;
    metadata_calls=0;pressure_at=5;pressure_available=network_buffer_guard::kSpareHeapBytes+128;
    ExpectTrue("local mid-index growth refused",!growing.Index(archive,&partial)&&partial.empty()&&partial.capacity()==0&&growing.IndexMemoryFailure());
    pressure_at=0;budget.store(UINT64_MAX);
    ExpectTrue("retry after partial index release",growing.Index(archive,&partial)&&partial.size()==19);
    for(size_t i=0;i<partial.size();i++)ExpectEq("mid-index retry exact",partial[i].normalized_path,expected[i]);
    // Optional metadata under pressure: enough for pages and vector reuse,
    // not enough for parser/decompressor reserve. The pages stay usable.
    budget.store(network_buffer_guard::kSpareHeapBytes+80*1024);
    ExpectTrue("page index survives skipped ComicInfo",constrained.Index(archive,&rows,&marks)&&rows.size()==19&&marks.empty()&&!constrained.IndexMemoryFailure());
    ExpectTrue("optional bookmarks return unavailable",!ReadComicInfoBookmarks(archive,&marks)&&marks.empty());
    const std::string large_metadata=std::string(archive)+".metaheap";
    budget.store(network_buffer_guard::kSpareHeapBytes+512*1024);
    ExpectTrue("large metadata parser reserve refusal",constrained.Index(large_metadata,&rows,&marks)&&rows.size()==3&&marks.empty()&&!constrained.IndexMemoryFailure());
    ExpectTrue("standalone large metadata reserve refusal",!ReadComicInfoBookmarks(large_metadata,&marks)&&marks.empty());
    budget.store(UINT64_MAX);
    ExpectTrue("large metadata exact retry",constrained.Index(large_metadata,&rows,&marks)&&rows.size()==3&&marks.size()==2&&marks[1].image_index==2&&marks[1].title=="Third");

    budget.store(UINT64_MAX);
    ExpectTrue("bookmarks recover with heap",constrained.Index(archive,&rows,&marks)&&marks.size()==2);
    ExpectEq("restored title",marks[1].title,"Chapter five");
    ExpectTrue("reader exact after pressure",constrained.Read(archive,rows[0],&bytes,1024));
    ExpectEq("payload after pressure",std::string(bytes.begin(),bytes.end()),expected[0]);
    CbzArchiveReader coldReader; std::vector<unsigned char> coldBytes;
    budget.store(network_buffer_guard::kSpareHeapBytes); int opensBefore=archive_opens;
    ExpectTrue("cold reopen refuses path allocation",!coldReader.Read(archive,rows[0],&coldBytes,1024)&&coldBytes.empty()&&archive_opens==opensBefore);
    budget.store(UINT64_MAX);
    ExpectTrue("cold reopen retry",coldReader.Read(archive,rows[0],&coldBytes,1024));
    ExpectEq("cold reopen exact payload",std::string(coldBytes.begin(),coldBytes.end()),expected[0]);
    puts("PASS local page index low-heap refusal, mid-index growth rollback, optional ComicInfo, exact retry");
  }
#endif

  puts("PASS: CBZ natural order, ZIP reads, ComicInfo and 4 bounded-index rejection cases");
  return 0;
}
