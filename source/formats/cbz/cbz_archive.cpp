#include "formats/cbz/cbz_archive.h"
#include "manga_online.h"
#include "shared/fixed_layout_perf.h"

#include "formats/common/zip_read_utils.h"
#include "formats/common/xml_parse_utils.h"
#include "minizip/unzip.h"
#include "shared/zip_cbz_window.h"
#include "shared/string_utils.h"
#include "shared/network_buffer_guard.h"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace {

static thread_local char g_last_cbz_archive_error[192] = "";

void SetLastCbzArchiveError(const char *message) {
  if (!message)
    message = "";

  std::snprintf(g_last_cbz_archive_error, sizeof(g_last_cbz_archive_error),
                "%s", message);
}

struct ScopedZipArchive {
  explicit ScopedZipArchive(const std::string &path)
      : uf(zip_cbz_window::Open(path.c_str())) {}

  ~ScopedZipArchive() {
    if (uf)
      unzClose(uf);
  }

  bool ok() const {
    return uf != NULL;
  }

  unzFile uf;

private:
  ScopedZipArchive(const ScopedZipArchive &);
  ScopedZipArchive &operator=(const ScopedZipArchive &);
};

struct ScopedCurrentZipEntry {
  explicit ScopedCurrentZipEntry(unzFile file) : uf(file), opened(false) {}

  bool Open() {
    opened = (unzOpenCurrentFile(uf) == UNZ_OK);
    return opened;
  }

  int Close() {
    if (!opened) return UNZ_PARAMERROR;
    opened = false;
    return unzCloseCurrentFile(uf);
  }

  ~ScopedCurrentZipEntry() {
    if (opened)
      Close();
  }

  unzFile uf;
  bool opened;

private:
  ScopedCurrentZipEntry(const ScopedCurrentZipEntry &);
  ScopedCurrentZipEntry &operator=(const ScopedCurrentZipEntry &);
};

std::string NormalizeCbzEntryName(const std::string &name) {
  std::string out = name;

  std::replace(out.begin(), out.end(), '\\', '/');

  while (out.size() >= 2 && out[0] == '.' && out[1] == '/')
    out.erase(0, 2);

  while (!out.empty() && out[0] == '/')
    out.erase(out.begin());

  return out;
}

bool IsSupportedCbzImagePath(const std::string &path) {
  const char *name = path.c_str();
#if defined(M3_COVER_CODECS)
  // Downloaded chapters already store validated WebP bodies with this
  // extension, and the same build includes DecodeWebpPage. Index them too.
  if (HasExtCI(name, ".webp"))
    return true;
#endif

  return HasExtCI(name, ".jpg") ||
         HasExtCI(name, ".jpeg") ||
         HasExtCI(name, ".png");
}

bool IsAsciiDigit(char c) {
  return c >= '0' && c <= '9';
}

bool NaturalPathLess(const std::string &a, const std::string &b) {
  size_t i = 0, j = 0;
  while (i < a.size() && j < b.size()) {
    if (IsAsciiDigit(a[i]) && IsAsciiDigit(b[j])) {
      size_t a_end = i, b_end = j;
      while (a_end < a.size() && IsAsciiDigit(a[a_end]))
        a_end++;
      while (b_end < b.size() && IsAsciiDigit(b[b_end]))
        b_end++;
      size_t a_digits = i, b_digits = j;
      while (a_digits < a_end && a[a_digits] == '0')
        a_digits++;
      while (b_digits < b_end && b[b_digits] == '0')
        b_digits++;

      // Compare arbitrary-length numbers without conversion or allocation.
      if (a_end - a_digits != b_end - b_digits)
        return a_end - a_digits < b_end - b_digits;
      for (size_t n = 0; n < a_end - a_digits; n++) {
        if (a[a_digits + n] != b[b_digits + n])
          return a[a_digits + n] < b[b_digits + n];
      }
      // Equal values: fewer leading zeroes first. Resolve this before the
      // rest of the path so distinct directory names stay grouped together.
      if (a_end - i != b_end - j)
        return a_end - i < b_end - j;
      i = a_end;
      j = b_end;
    } else {
      if (a[i] != b[j])
        return (unsigned char)a[i] < (unsigned char)b[j];
      i++;
      j++;
    }
  }
  return i == a.size() && j < b.size();
}

struct ZipEntryInfo {
  std::string raw_name;
  std::string normalized_name;
  unz_file_info file_info;
};

// Protect the small Old 3DS heap against a corrupt or hostile central directory.
// This generous envelope is for an entire local omnibus, not just a chapter.
constexpr size_t kMaxLocalZipEntries = 16384;
constexpr size_t kMaxLocalPages = 8192;
constexpr size_t kMaxLocalIndexNameBytes = 2u * 1024u * 1024u;
constexpr size_t kMaxLocalBookmarks = 4096;

// Account for the new allocation while the old vector storage is still
// live. Move entry-owned strings into the vector, so growth never copies
// their backing allocations. The reserve protects decode/UI work.
template <typename Item>
bool ReserveIndexItem(std::vector<Item> &items, size_t limit, size_t extra = 0) {
  const size_t needed = items.size() + 1;
  if (needed > limit) return false;
  const size_t capacity = items.capacity();
  const size_t next = needed > capacity
      ? std::min(limit, std::max(needed, capacity * 2)) : capacity;
  const size_t charge = extra + (next > capacity ? next * sizeof(Item) + 64 : 0);
  if (charge && !network_buffer_guard::Allow(0, charge, charge, false))
    return false;
  if (next > capacity) items.reserve(next);
  return true;
}
bool LocalNameRoom(size_t name_bytes) {
  if (name_bytes > (SIZE_MAX - 66) / 2) return false;
  const size_t charge = 2 * (name_bytes + 1) + 64;
  return network_buffer_guard::Allow(0, charge, charge, false);
}

template <typename Callback>
bool ForEachZipEntry(unzFile uf, Callback callback, bool *memory_failure = nullptr) {
  if (!uf) return false;
  unz_global_info gi = {};
  if (unzGetGlobalInfo(uf, &gi) != UNZ_OK || gi.number_entry > kMaxLocalZipEntries) {
    SetLastCbzArchiveError("CBZ entry count exceeds safe limit");
    return false;
  }
  size_t scanned = 0;
  int rc = unzGoToFirstFile(uf);
  while (rc == UNZ_OK) {
    if (++scanned > kMaxLocalZipEntries) {
      SetLastCbzArchiveError("CBZ entry count exceeds safe limit");
      return false;
    }
    char fname[1024] = {};
    unz_file_info fi = {};

    if (unzGetCurrentFileInfo(uf, &fi, fname, sizeof(fname), NULL, 0, NULL,
                              0) == UNZ_OK) {
      if (fi.size_filename >= sizeof(fname) ||
          std::strlen(fname) != fi.size_filename) {
        SetLastCbzArchiveError("invalid or oversized CBZ entry name");
        return false;
      }
      if (!LocalNameRoom(fi.size_filename)) {
        if (memory_failure) *memory_failure = true;
        SetLastCbzArchiveError("CBZ page index memory unavailable");
        return false;
      }
      ZipEntryInfo entry;
      entry.raw_name = fname;
      entry.normalized_name = NormalizeCbzEntryName(entry.raw_name);
      entry.file_info = fi;

      if (callback(entry)) return true;
    } else {
      SetLastCbzArchiveError("CBZ entry info read failed");
      return false;
    }
    rc = unzGoToNextFile(uf);
  }
  if (rc != UNZ_END_OF_LIST_OF_FILE) {
    SetLastCbzArchiveError("CBZ index read failed");
    return false;
  }
  return true;
}

bool ReadCurrentZipEntry(unzFile uf, unsigned long uncompressed_size,
                         std::vector<unsigned char> *out, size_t max_bytes) {
  const char *error_message = NULL;
  if (!zip_read_utils::ReadCurrentEntryBinary(
          uf, uncompressed_size, out, max_bytes, &error_message)) {
    SetLastCbzArchiveError(error_message);
    return false;
  }
  return true;
}

// A cached central-directory offset may outlive an archive replacement or
// stale index. CRC alone validates the payload, not that it is the requested
// page. Confirm the exact original member name before the offset fast path.
bool CurrentZipEntryMatches(unzFile uf,const std::string&path){
  char name[1024]={};unz_file_info fi={};
  if(path.empty()||path.size()>=sizeof(name)||
     unzGetCurrentFileInfo(uf,&fi,name,sizeof(name),NULL,0,NULL,0)!=UNZ_OK||
     fi.size_filename!=path.size())return false;
  return std::memcmp(name,path.data(),path.size())==0;
}
bool ReadLocatedZipEntry(unzFile uf, std::vector<unsigned char> *out,
                         size_t max_bytes) {
  unz_file_info fi = {};

  if (unzGetCurrentFileInfo(uf, &fi, NULL, 0, NULL, 0, NULL, 0) != UNZ_OK) {
    SetLastCbzArchiveError("zip entry info read failed");
    return false;
  }

  return ReadCurrentZipEntry(uf, fi.uncompressed_size, out, max_bytes);
}

bool IsComicInfoXmlEntry(const std::string &path) {
  // Avoid allocating a lowercase copy of every filename.
  static const char suffix[] = "comicinfo.xml";
  const size_t n = sizeof(suffix) - 1;
  if (path.size() < n) return false;
  const size_t start = path.size() - n;
  if (start && path[start - 1] != '/') return false;
  for (size_t i = 0; i < n; ++i) {
    char c = path[start + i];
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    if (c != suffix[i]) return false;
  }
  return true;
}

// ComicInfo Image is a zero-based page index. Parse only bounded decimal
// values; atoi accepts junk as page zero and may overflow on malformed input.
static int ComicInfoImageIndex(const char *text) {
  if (!text) return -1;
  auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
  while (space(*text)) ++text;
  if (*text == '+') ++text;
  if (*text < '0' || *text > '9') return -1;
  unsigned index = 0;
  do {
    const unsigned digit = (unsigned)(*text++ - '0');
    if (index > (kMaxLocalPages - 1 - digit) / 10u) return -1;
    index = index * 10u + digit;
  } while (*text >= '0' && *text <= '9');
  while (space(*text)) ++text;
  return *text ? -1 : (int)index;
}

struct ComicInfoParseState {
  std::vector<CbzComicInfoBookmark> *out;
  bool in_pages;
  bool memory_failure;
};

static void XMLCALL ComicInfoStartElement(void *user_data, const XML_Char *name,
                                          const XML_Char **atts) {
  ComicInfoParseState *state = static_cast<ComicInfoParseState *>(user_data);

  if (strcmp(name, "Pages") == 0) {
    state->in_pages = true;
    return;
  }

  if (state->memory_failure || !state->in_pages || strcmp(name, "Page") != 0)
    return;

  int image_index = -1;
  const char *bookmark = NULL;

  for (int i = 0; atts[i]; i += 2) {
    if (strcmp(atts[i], "Image") == 0) {
      image_index = ComicInfoImageIndex(atts[i + 1]);
    } else if (strcmp(atts[i], "Bookmark") == 0 && atts[i + 1][0] != '\0') {
      bookmark = atts[i + 1];
    }
  }

  if (image_index >= 0 && bookmark && state->out->size() < kMaxLocalBookmarks && std::strlen(bookmark) <= 512) {
    if (!ReserveIndexItem(*state->out, kMaxLocalBookmarks, std::strlen(bookmark) + 65)) {
      state->memory_failure = true;
      return;
    }
    state->out->emplace_back();
    auto &entry = state->out->back();
    entry.image_index = image_index;
    entry.title = bookmark;
  }
}

static void XMLCALL ComicInfoEndElement(void *user_data, const XML_Char *name) {
  ComicInfoParseState *state = static_cast<ComicInfoParseState *>(user_data);

  if (strcmp(name, "Pages") == 0)
    state->in_pages = false;
}

static bool ComicInfoMemoryAbort(void *user_data) {
  return static_cast<ComicInfoParseState *>(user_data)->memory_failure;
}

void ReadCurrentComicInfo(unzFile uf, size_t expected_bytes,
                         std::vector<CbzComicInfoBookmark> *out) {
  // ComicInfo is optional. Refuse its decompressor/parser buffers if there
  // is no spare room, rather than losing the usable page index.
  if (!expected_bytes || expected_bytes >= 2u * 1024u * 1024u) {
    std::vector<CbzComicInfoBookmark>().swap(*out);
    return;
  }
  // Expat may retain a long token and grow its buffer geometrically; budget
  // proportionally to the declared (already bounded) optional entry.
  const size_t parserBudget = 128u * 1024u + expected_bytes * 3u;
  if (!network_buffer_guard::Allow(0, parserBudget, parserBudget, false)) {
    std::vector<CbzComicInfoBookmark>().swap(*out);
    return;
  }
  ScopedCurrentZipEntry current(uf);
  if (!current.Open())
    return;

  ComicInfoParseState state;
  state.out = out;
  state.in_pages = false;
  state.memory_failure = false;

  xml_parse_utils::XmlParserOptions opts;
  opts.start_element = ComicInfoStartElement;
  opts.end_element = ComicInfoEndElement;
  opts.user_data = &state;
  opts.abort_parse = ComicInfoMemoryAbort;
  const auto result = xml_parse_utils::ParseXmlZipEntry(uf, opts, 4096);
  const int crc_status = current.Close();
  if (state.memory_failure || !result.ok ||
      result.bytes_consumed != expected_bytes || crc_status != UNZ_OK)
    std::vector<CbzComicInfoBookmark>().swap(*out);
}

} // namespace

bool IndexCbzArchiveEntries(const std::string &archive_path,
                            std::vector<CbzPageEntry> *entries) {
  CbzArchiveReader reader;
  return reader.Index(archive_path, entries);
}

bool CbzArchiveReader::Index(const std::string &archive_path,
                             std::vector<CbzPageEntry> *entries,
                             std::vector<CbzComicInfoBookmark> *bookmarks) {
  Close();
  if (bookmarks)
    bookmarks->clear();
  if (entries)
    entries->clear();
  if (!entries || archive_path.empty())
    return false;

  SetLastCbzArchiveError("");

#ifdef MANGA3DS_ONLINE
  if(manga_online::IsVirtual(archive_path)){
    const bool ok=manga_online::Index(archive_path,entries,&index_memory_failure_);
    if(!ok)SetLastCbzArchiveError(index_memory_failure_?"online page index memory unavailable":"online page index invalid");
    return ok;
  }
#endif
  if (archive_path.size() > path_.capacity() && !LocalNameRoom(archive_path.size())) {
    std::vector<CbzPageEntry>().swap(*entries);
    if (bookmarks) std::vector<CbzComicInfoBookmark>().swap(*bookmarks);
    index_memory_failure_ = true;
    SetLastCbzArchiveError("CBZ page index memory unavailable");
    return false;
  }
  // Allocate the path before opening the ZIP/window, not after its C
  // allocations have consumed the checked margin.
  path_ = archive_path;
  archive_ = zip_cbz_window::Open(archive_path.c_str());
  if (!archive_) {
    path_.clear();
    SetLastCbzArchiveError("unable to open CBZ archive");
    return false;
  }

  bool comic_info_checked = false, index_limit = false, memory_failure = false;
  size_t name_bytes = 0;
  const bool scanned = ForEachZipEntry(archive_, [&](ZipEntryInfo &zip_entry) {
    const std::string &normalized = zip_entry.normalized_name;
    if (bookmarks && !comic_info_checked && IsComicInfoXmlEntry(normalized) &&
        zip_entry.file_info.uncompressed_size > 0 &&
        zip_entry.file_info.uncompressed_size < 2u * 1024u * 1024u) {
      comic_info_checked = true;
      ReadCurrentComicInfo(archive_, (size_t)zip_entry.file_info.uncompressed_size, bookmarks);
    }

    if (!normalized.empty() && normalized[normalized.size() - 1] != '/' &&
        IsSupportedCbzImagePath(normalized)) {
      const size_t names = zip_entry.raw_name.size() + normalized.size();
      if (entries->size() >= kMaxLocalPages || names > kMaxLocalIndexNameBytes - name_bytes) {
        index_limit = true;
        return true;
      }
      if (!ReserveIndexItem(*entries, kMaxLocalPages)) {
        memory_failure = true;
        SetLastCbzArchiveError("CBZ page index memory unavailable");
        return true;
      }
      name_bytes += names;
      entries->emplace_back();
      auto &entry = entries->back();
      entry.path = std::move(zip_entry.raw_name);
      entry.normalized_path = std::move(zip_entry.normalized_name);
      entry.offset = unzGetOffset(archive_);
      entry.uncompressed_size = zip_entry.file_info.uncompressed_size;
    }

    return false;
  }, &memory_failure);

  if (!scanned || index_limit || memory_failure) {
    if (index_limit) SetLastCbzArchiveError("CBZ page index exceeds safe limit");
    // Release retained heap, not just elements, after rejecting the archive.
    std::vector<CbzPageEntry>().swap(*entries);
    if (bookmarks) std::vector<CbzComicInfoBookmark>().swap(*bookmarks);
    Close();
    index_memory_failure_ = memory_failure;
    return false;
  }

  std::sort(entries->begin(), entries->end(),
            [](const CbzPageEntry &a, const CbzPageEntry &b) {
              return NaturalPathLess(a.normalized_path, b.normalized_path);
            });

  if (entries->empty()) {
    SetLastCbzArchiveError("no supported image entries found in CBZ");
    if (bookmarks)
      bookmarks->clear();
    Close();
    return false;
  }

  if (bookmarks)
    std::sort(bookmarks->begin(), bookmarks->end(),
              [](const CbzComicInfoBookmark &a, const CbzComicInfoBookmark &b) {
                return a.image_index < b.image_index;
              });
  return true;
}

CbzArchiveReader::CbzArchiveReader() : archive_(NULL), path_() {}

CbzArchiveReader::~CbzArchiveReader() { Close(); }

void CbzArchiveReader::Swap(CbzArchiveReader &other) {
  std::swap(archive_, other.archive_);
  path_.swap(other.path_);
  std::swap(index_memory_failure_,other.index_memory_failure_);
}

void CbzArchiveReader::Close() {
  if (archive_)
    unzClose(archive_);
  archive_ = NULL;
  path_.clear();
  index_memory_failure_=false;
}

bool CbzArchiveReader::Read(const std::string &archive_path,
                              const CbzPageEntry &entry,
                              std::vector<unsigned char> *out,
                              size_t max_bytes) {
  if (!out || archive_path.empty() || entry.path.empty())
    return false;

  out->clear();
  SetLastCbzArchiveError("");

#ifdef MANGA3DS_ONLINE
  if(manga_online::IsVirtual(archive_path)) return manga_online::Read(entry,out,max_bytes);
#endif

  // Entry identity is separate from the viewer identity. Preserve both names
  // so reads for covers/prefetch can also be attributed without global state.
  fixed_perf::Document(&entry, "CBZ_ZIP", archive_path.c_str());
  fixed_perf::Document(&entry, "CBZ_ENTRY", entry.path.c_str());
  if (archive_ && path_ != archive_path)
    Close();
  if (!archive_) {
    if (archive_path.size() > path_.capacity() && !LocalNameRoom(archive_path.size())) {
      SetLastCbzArchiveError("zip entry buffer unavailable");
      return false;
    }
    path_ = archive_path;
    fixed_perf::Timer perf_open(&entry, -1, -1, "cbz.zip_open");
    archive_ = zip_cbz_window::Open(archive_path.c_str());
    perf_open.End(archive_ ? 1 : 0);
    if (!archive_) {
      path_.clear();
      SetLastCbzArchiveError("unable to reopen CBZ archive");
      return false;
    }
  } else {
    fixed_perf::Record(&entry, -1, -1, "cbz.zip_reuse", 0, 1);
  }

  const auto read_entry = [&](bool indexed_size) {
    fixed_perf::Timer perf_read(&entry, -1, -1, "cbz.zip_read_inflate");
    const bool ok = indexed_size
        ? ReadCurrentZipEntry(archive_, entry.uncompressed_size, out, max_bytes)
        : ReadLocatedZipEntry(archive_, out, max_bytes);
    perf_read.End(ok ? 1 : 0, out->size());
    return ok;
  };
  if (entry.offset != 0) {
    fixed_perf::Timer perf_locate(&entry, -1, -1, "cbz.zip_locate_offset");
    const int rc = unzSetOffset(archive_, entry.offset);
    perf_locate.End(rc == UNZ_OK ? 1 : 0);
    if (rc == UNZ_OK && CurrentZipEntryMatches(archive_,entry.path)) {
      if (read_entry(true)) return true;
      // The exact member was opened and its complete payload failed the
      // ZIP CRC. Looking up the same name cannot repair this data. Preserve
      // fallback for stale sizes, offsets and transient I/O.
      if (std::strcmp(GetLastCbzArchiveError(), "zip entry CRC mismatch") == 0) {
        Close();
        return false;
      }
    }
  }

  fixed_perf::Timer perf_locate(&entry, -1, -1, "cbz.zip_locate_name");
  // ZIP entry names can differ only by case. Prefer the exact member;
  // retain the legacy case-insensitive fallback only when it is absent.
  int rc = unzLocateFile(archive_, entry.path.c_str(), 1);
  if(rc!=UNZ_OK)rc=unzLocateFile(archive_,entry.path.c_str(),2);
  perf_locate.End(rc == UNZ_OK ? 1 : 0);
  if (rc != UNZ_OK) {
    SetLastCbzArchiveError("zip entry locate failed");
    Close();
    return false;
  }

  const bool ok = read_entry(false);
  if (!ok)
    Close();
  else
    SetLastCbzArchiveError("");
  return ok;
}

bool ReadCbzArchiveEntryBytes(const std::string &archive_path,
                              const CbzPageEntry &entry,
                              std::vector<unsigned char> *out,
                              size_t max_bytes) {
  CbzArchiveReader reader;
  return reader.Read(archive_path, entry, out, max_bytes);
}

const char *GetLastCbzArchiveError() {
  return g_last_cbz_archive_error;
}

bool ReadComicInfoBookmarks(const std::string &archive_path,
                            std::vector<CbzComicInfoBookmark> *out) {
  if (!out || archive_path.empty())
    return false;

  out->clear();

  ScopedZipArchive archive(archive_path);
  if (!archive.ok())
    return false;

  bool found = false;

  const bool scanned = ForEachZipEntry(archive.uf, [&](const ZipEntryInfo &zip_entry) {
    const unz_file_info &fi = zip_entry.file_info;

    if (!IsComicInfoXmlEntry(zip_entry.normalized_name))
      return false;

    if (fi.uncompressed_size == 0 || fi.uncompressed_size >= 2u * 1024u * 1024u)
      return false;

    ReadCurrentComicInfo(archive.uf, (size_t)fi.uncompressed_size, out);
    found = true;
    return true;
  });

  if (!scanned || !found || out->empty()) { out->clear(); return false; }

  std::sort(out->begin(), out->end(),
            [](const CbzComicInfoBookmark &a, const CbzComicInfoBookmark &b) {
              return a.image_index < b.image_index;
            });

  return true;
}
