// R11C-DOWNLOAD-FINAL: zero-seek sequential ZIP 2.0 STORE writer for CBZ chapters.
// Pure C++11 header (zero 3DS dependencies) for host/ASan/UBSan/TSan testing.
//
// Design goals (verified against the physical R11 logs):
//   - Images (JPEG/PNG/WebP) are already compressed; STORE (method=0) preserves
//     the original bytes with zero quality loss and zero deflate CPU cost.
//   - CRC-32 is computed upfront so each Local File Header is written once with
//     final crc32/sizes: ZERO backward fseek(), ZERO 4-byte patches, ZERO ftell().
//   - A single reusable buffer owns all SD writes (setvbuf _IONBF + our big
//     buffer => no newlib 1 KiB double buffering). Entries that fit the buffer
//     are coalesced with the header and neighbouring entries into ONE large
//     sequential fwrite, avoiding tiny writes.
//   - Every failure records the exact stage, errno and message; nothing is
//     hidden. bytesWritten stays equal to the expected archive size.
//   - 100% standard ZIP 2.0 compatible with minizip/unzip,
//     IndexCbzArchiveEntries(), ReadCbzArchiveEntryBytes() and Python zipfile.
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace fast_cbz {

struct Stats {
  uint64_t bytesWritten = 0;      // archive bytes queued (headers+payload+CD+EOCD)
  uint64_t payloadBytes = 0;      // image payload bytes only
  uint64_t crcMs = 0;
  uint64_t writeMs = 0;           // wall time inside fwrite only
  uint64_t flushMs = 0;           // wall time inside final fflush
  uint64_t syncMs = 0;            // wall time inside fsync
  uint64_t closeMs = 0;           // wall time inside fclose
  uint64_t writeBytes = 0;        // bytes actually accepted by fwrite
  uint64_t maxWriteCallMs = 0;    // slowest single fwrite call
  uint64_t maxWriteCallBytes = 0; // largest single fwrite payload
  uint32_t entries = 0;
  uint32_t writeCalls = 0;        // number of fwrite calls
  uint32_t shortWrites = 0;       // fwrite calls that wrote less than requested
  uint32_t seeks = 0;             // always 0 by design
  int lastErrno = 0;              // errno of the first failure (0 if none)
};

// Fast slice-by-4 IEEE 802.3 CRC-32 (polynomial 0xEDB88320).
// Matches zlib's crc32() bit-for-bit with zero external dependency.
inline const uint32_t (*Crc32Tables())[256] {
  static bool init = false;
  static uint32_t tables[4][256];
  if (!init) {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k)
        c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
      tables[0][i] = c;
    }
    for (int t = 1; t < 4; ++t) {
      for (uint32_t i = 0; i < 256; ++i) {
        const uint32_t prev = tables[t - 1][i];
        tables[t][i] = (prev >> 8) ^ tables[0][prev & 0xFFu];
      }
    }
    init = true;
  }
  return tables;
}

inline uint32_t Crc32(const uint8_t *data, size_t len, uint32_t seed = 0) {
  if (!data || len == 0)
    return seed;
  const uint32_t (*T)[256] = Crc32Tables();
  uint32_t c = ~seed;
  size_t i = 0;
  while (i + 4 <= len) {
    uint32_t w = 0;
    std::memcpy(&w, data + i, 4);
    c ^= w;
    c = T[3][c & 0xFFu] ^
        T[2][(c >> 8) & 0xFFu] ^
        T[1][(c >> 16) & 0xFFu] ^
        T[0][(c >> 24) & 0xFFu];
    i += 4;
  }
  while (i < len) {
    c = (c >> 8) ^ T[0][(c ^ data[i]) & 0xFFu];
    ++i;
  }
  return ~c;
}

inline void PutU16(uint8_t *p, uint16_t v) {
  p[0] = (uint8_t)(v & 0xFFu);
  p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

inline void PutU32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v & 0xFFu);
  p[1] = (uint8_t)((v >> 8) & 0xFFu);
  p[2] = (uint8_t)((v >> 16) & 0xFFu);
  p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

// Optional monotonic millisecond clock callback for instrumentation.
typedef uint64_t (*ClockMsFn)();

class Writer {
 public:
  static const size_t kMinBufferBytes = 16u * 1024u;
  static const size_t kDefaultBufferBytes = 256u * 1024u;
  static const size_t kMaxEntries = 65535u;
  static const uint64_t kMaxArchiveBytes = 0xFFFFFF00ull; // stay strictly below 4 GiB ZIP32 limit

  explicit Writer(size_t bufferBytes = kDefaultBufferBytes, ClockMsFn clockMs = nullptr)
      : bufferBytes_(bufferBytes < kMinBufferBytes ? kMinBufferBytes : bufferBytes),
        clockMs_(clockMs) {}

  ~Writer() {
    Abort();
  }

  Writer(const Writer &) = delete;
  Writer &operator=(const Writer &) = delete;

  void SetBufferSize(size_t bufferBytes) {
    if (!fp_) {
      bufferBytes_ = bufferBytes < kMinBufferBytes ? kMinBufferBytes : bufferBytes;
      if (buf_.size() != bufferBytes_ && buf_.size() < bufferBytes_)
        buf_.clear();
    }
  }

  void SetClock(ClockMsFn clockMs) { clockMs_ = clockMs; }

  bool Open(const std::string &path) {
    Abort();
    stats_ = Stats();
    centralDir_.clear();
    offset_ = 0;
    bufUsed_ = 0;
    failed_ = false;
    lastError_.clear();
    lastErrorStage_.clear();
    lastErrno_ = 0;

    if (path.empty()) {
      Fail("open", "empty path", EINVAL);
      return false;
    }
    if (buf_.size() != bufferBytes_)
      buf_.assign(bufferBytes_, 0);

    errno = 0;
    fp_ = std::fopen(path.c_str(), "wb");
    if (!fp_) {
      const int e = errno;
      Fail("open", "fopen failed", e);
      return false;
    }
    // Disable libc internal buffering so our single large write buffer owns all
    // SD writes directly with zero double-buffering.
    if (std::setvbuf(fp_, nullptr, _IONBF, 0) != 0) {
      // Not fatal: continue with libc's buffering; errors are still checked.
    }
    return true;
  }

  bool AddStoredFile(const char *name, const uint8_t *data, size_t len) {
    if (!fp_ || failed_) {
      if (lastError_.empty()) Fail("add", "writer not open", 0);
      return false;
    }
    if (!name || !*name) {
      Fail("add", "empty entry name", EINVAL);
      return false;
    }
    if (len > 0 && !data) {
      Fail("add", "null payload", EINVAL);
      return false;
    }
    const size_t nameLen = std::strlen(name);
    if (nameLen == 0 || nameLen > 0xFFFFu) {
      Fail("add", "invalid entry name length", EINVAL);
      return false;
    }
    if (stats_.entries >= kMaxEntries) {
      Fail("add", "too many zip entries", 0);
      return false;
    }
    if ((uint64_t)len > 0xFFFFFFFFull) {
      Fail("add", "entry exceeds ZIP32 limit", 0);
      return false;
    }
    const uint64_t entryBytes = 30ull + (uint64_t)nameLen + (uint64_t)len;
    const uint64_t cdEntryBytes = 46ull + (uint64_t)nameLen;
    if (entryBytes > 0xFFFFFF00ull) {
      Fail("add", "entry too large for buffer address space", 0);
      return false;
    }
    if (offset_ > kMaxArchiveBytes ||
        entryBytes > kMaxArchiveBytes - offset_ ||
        (uint64_t)centralDir_.size() + cdEntryBytes > kMaxArchiveBytes - (offset_ + entryBytes)) {
      Fail("add", "archive exceeds ZIP32 limit", 0);
      return false;
    }

    const uint64_t tCrc0 = NowMs();
    const uint32_t crc = Crc32(data, len);
    const uint64_t tCrc1 = NowMs();
    if (tCrc1 > tCrc0) stats_.crcMs += (tCrc1 - tCrc0);

    const uint32_t localOffset = (uint32_t)offset_;
    const uint32_t size32 = (uint32_t)len;

    // 30-byte Local File Header (method=0 STORE, flags=0, final CRC/sizes upfront).
    uint8_t lfh[30];
    std::memset(lfh, 0, sizeof(lfh));
    PutU32(lfh + 0, 0x04034B50u);  // local file header signature
    PutU16(lfh + 4, 20u);          // version needed to extract (2.0)
    PutU16(lfh + 6, 0u);           // general purpose bit flag
    PutU16(lfh + 8, 0u);           // compression method: STORE
    PutU16(lfh + 10, 0u);          // mod time
    PutU16(lfh + 12, 0u);          // mod date
    PutU32(lfh + 14, crc);         // crc-32
    PutU32(lfh + 18, size32);      // compressed size
    PutU32(lfh + 22, size32);      // uncompressed size
    PutU16(lfh + 26, (uint16_t)nameLen);
    PutU16(lfh + 28, 0u);          // extra field length

    // Coalescing: if the whole entry fits in our reusable buffer, make room
    // first so header+name+payload are written in ONE sequential fwrite.
    const size_t entryLen = (size_t)entryBytes;
    if (entryLen <= buf_.size() && buf_.size() - bufUsed_ < entryLen) {
      if (!FlushBuffer())
        return false;
    }

    if (!WriteBuffered(lfh, sizeof(lfh)) ||
        !WriteBuffered(reinterpret_cast<const uint8_t *>(name), nameLen) ||
        (len > 0 && !WriteBuffered(data, len))) {
      return false;
    }
    offset_ += entryBytes;

    // Append Central Directory record in memory (written sequentially in Finish).
    const size_t cdPos = centralDir_.size();
    centralDir_.resize(cdPos + 46 + nameLen);
    uint8_t *cd = centralDir_.data() + cdPos;
    std::memset(cd, 0, 46);
    PutU32(cd + 0, 0x02014B50u);   // central file header signature
    PutU16(cd + 4, 20u);           // version made by
    PutU16(cd + 6, 20u);           // version needed to extract
    PutU16(cd + 8, 0u);            // flags
    PutU16(cd + 10, 0u);           // method: STORE
    PutU16(cd + 12, 0u);           // mod time
    PutU16(cd + 14, 0u);           // mod date
    PutU32(cd + 16, crc);          // crc-32
    PutU32(cd + 20, size32);       // compressed size
    PutU32(cd + 24, size32);       // uncompressed size
    PutU16(cd + 28, (uint16_t)nameLen);
    PutU16(cd + 30, 0u);           // extra field length
    PutU16(cd + 32, 0u);           // file comment length
    PutU16(cd + 34, 0u);           // disk number start
    PutU16(cd + 36, 0u);           // internal file attributes
    PutU32(cd + 38, 0u);           // external file attributes
    PutU32(cd + 42, localOffset);  // relative offset of local header
    std::memcpy(cd + 46, name, nameLen);

    stats_.entries += 1u;
    stats_.payloadBytes += (uint64_t)len;
    return true;
  }

  bool Finish(bool doSync = true) {
    if (!fp_) {
      if (lastError_.empty()) Fail("finish", "writer not open", 0);
      return false;
    }
    bool ok = !failed_;
    if (ok) {
      const uint32_t cdOffset = (uint32_t)offset_;
      const uint32_t cdSize = (uint32_t)centralDir_.size();
      if (!centralDir_.empty()) {
        ok = WriteBuffered(centralDir_.data(), centralDir_.size());
        if (ok) offset_ += (uint64_t)centralDir_.size();
      }
      if (ok) {
        uint8_t eocd[22];
        std::memset(eocd, 0, sizeof(eocd));
        PutU32(eocd + 0, 0x06054B50u); // end of central dir signature
        PutU16(eocd + 4, 0u);          // disk number
        PutU16(eocd + 6, 0u);          // cd start disk
        PutU16(eocd + 8, (uint16_t)stats_.entries);
        PutU16(eocd + 10, (uint16_t)stats_.entries);
        PutU32(eocd + 12, cdSize);
        PutU32(eocd + 16, cdOffset);
        PutU16(eocd + 20, 0u);         // comment length
        ok = WriteBuffered(eocd, sizeof(eocd));
        if (ok) offset_ += (uint64_t)sizeof(eocd);
      }
      if (ok) ok = FlushBuffer();
      if (ok) {
        const uint64_t tf0 = NowMs();
        errno = 0;
        const int flushRc = std::fflush(fp_);
        const int flushErr = errno;
        const bool hasError = std::ferror(fp_) != 0;
        const uint64_t tf1 = NowMs();
        if (tf1 > tf0) stats_.flushMs += (tf1 - tf0);
        if (flushRc != 0 || hasError) {
          Fail("flush", "fflush failed", flushRc != 0 ? flushErr : EIO);
          ok = false;
        }
      }
      if (ok && doSync) {
        const uint64_t ts0 = NowMs();
#ifdef _WIN32
        errno = 0;
        const int syncRc = _commit(_fileno(fp_));
#else
        errno = 0;
        const int syncRc = fsync(fileno(fp_));
#endif
        const int syncErr = errno;
        const uint64_t ts1 = NowMs();
        if (ts1 > ts0) stats_.syncMs += (ts1 - ts0);
        if (syncRc != 0) {
          Fail("fsync", "fsync failed", syncErr);
          ok = false;
        }
      }
    }

    const uint64_t tc0 = NowMs();
    errno = 0;
    const int closeRc = std::fclose(fp_);
    const int closeErr = errno;
    const uint64_t tc1 = NowMs();
    if (tc1 > tc0) stats_.closeMs += (tc1 - tc0);
    fp_ = nullptr;
    bufUsed_ = 0;
    centralDir_.clear();

    if (closeRc != 0) {
      if (lastError_.empty()) Fail("close", "fclose failed", closeErr);
      ok = false;
    }
    stats_.bytesWritten = offset_;
    stats_.lastErrno = lastErrno_;
    if (!ok) failed_ = true;
    return ok;
  }

  void Abort() {
    if (fp_) {
      std::fclose(fp_);
      fp_ = nullptr;
    }
    bufUsed_ = 0;
    centralDir_.clear();
  }

  // Release the reusable write buffer when the download queue finishes.
  void ReleaseBuffer() {
    Abort();
    std::vector<uint8_t>().swap(buf_);
  }

  bool IsOpen() const { return fp_ != nullptr; }
  bool Failed() const { return failed_; }
  const std::string &LastError() const { return lastError_; }
  const std::string &LastErrorStage() const { return lastErrorStage_; }
  int LastErrno() const { return lastErrno_; }
  const Stats &GetStats() const { return stats_; }
  size_t BufferCapacity() const { return buf_.capacity(); }
  uint64_t ExpectedArchiveBytes() const { return offset_; }

 private:
  uint64_t NowMs() const { return clockMs_ ? clockMs_() : 0; }

  void Fail(const char *stage, const char *msg, int err) {
    failed_ = true;
    stats_.lastErrno = lastErrno_;
    if (lastError_.empty()) {
      lastErrorStage_ = stage ? stage : "";
      lastErrno_ = err;
      lastError_ = msg ? msg : "io error";
      stats_.lastErrno = err;
    }
  }

  bool RawWrite(const uint8_t *data, size_t len) {
    if (len == 0)
      return true;
    const uint64_t t0 = NowMs();
    errno = 0;
    const size_t wrote = std::fwrite(data, 1, len, fp_);
    const int writeErr = errno;
    const bool hasError = std::ferror(fp_) != 0;
    const uint64_t t1 = NowMs();
    const uint64_t dt = (t1 > t0) ? (t1 - t0) : 0;
    stats_.writeMs += dt;
    stats_.writeCalls += 1u;
    stats_.writeBytes += (uint64_t)wrote;
    if (dt > stats_.maxWriteCallMs) stats_.maxWriteCallMs = dt;
    if ((uint64_t)len > stats_.maxWriteCallBytes) stats_.maxWriteCallBytes = (uint64_t)len;
    if (wrote != len) {
      stats_.shortWrites += 1u;
      Fail("write", hasError ? "fwrite short write (I/O error)" : "fwrite short write",
           writeErr != 0 ? writeErr : (hasError ? EIO : ENOSPC));
      return false;
    }
    return true;
  }

  bool FlushBuffer() {
    if (bufUsed_ == 0)
      return true;
    if (!RawWrite(buf_.data(), bufUsed_))
      return false;
    bufUsed_ = 0;
    return true;
  }

  // Appends data to the reusable buffer (no offset_ bookkeeping here).
  bool WriteBuffered(const uint8_t *data, size_t len) {
    if (len == 0)
      return true;
    if (len <= buf_.size() - bufUsed_) {
      std::memcpy(buf_.data() + bufUsed_, data, len);
      bufUsed_ += len;
      return true;
    }
    if (bufUsed_ > 0) {
      if (!FlushBuffer())
        return false;
    }
    while (len >= buf_.size()) {
      if (!RawWrite(data, buf_.size()))
        return false;
      data += buf_.size();
      len -= buf_.size();
    }
    if (len > 0) {
      std::memcpy(buf_.data(), data, len);
      bufUsed_ = len;
    }
    return true;
  }

  FILE *fp_ = nullptr;
  size_t bufferBytes_ = kDefaultBufferBytes;
  ClockMsFn clockMs_ = nullptr;
  std::vector<uint8_t> buf_;
  size_t bufUsed_ = 0;
  std::vector<uint8_t> centralDir_;
  uint64_t offset_ = 0;
  bool failed_ = false;
  std::string lastError_;
  std::string lastErrorStage_;
  int lastErrno_ = 0;
  Stats stats_;
};

} // namespace fast_cbz
