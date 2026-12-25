// R12: physical SD availability is independent of reading history/progress.
// Host-testable selection, deletion report and libraryV2 D-record maintenance.
// Keep provider refs, favorites, history and all page/resume/progress keys.
#pragma once
#include "manga_unified.h"
#include <set>
#include <cstdint>
#include <limits>
#include <utility>
#include <string>
#include <vector>

namespace m3 { namespace sddelete {
using std::string;
using std::vector;

inline bool SafeCbzBasename(const string &name) {
  if (name.size() <= 4 || name.compare(name.size()-4, 4, ".cbz") != 0) return false;
  for (unsigned char c : name) {
    if (c < 32 || c == 127 || c == '/' || c == '\\' || c == ':') return false;
  }
  return true;
}

// Treat a standalone/local file as exactly one target. Never guess a series
// from similar titles, filename prefixes, or the user's catalogue language.
template<class Owner, class IsSeries>
inline vector<string> Plan(const vector<string> &files, const string &selected,
                           bool wholeSeries, Owner owner, IsSeries isSeries) {
  vector<string> out;
  if (!SafeCbzBasename(selected) ||
      std::find(files.begin(), files.end(), selected) == files.end()) return out;
  const string parent = owner(selected);
  wholeSeries = wholeSeries && isSeries(parent);
  std::set<string> seen;
  for (const auto &file : files) {
    if (!SafeCbzBasename(file)) continue;
    if (file != selected && (!wholeSeries || owner(file) != parent)) continue;
    if (seen.insert(file).second) out.push_back(file);
  }
  return out;
}

struct Result {
  vector<string> removed;
  unsigned failed = 0;
};

// No history or persistence side effects. Cancellation happens before calling
// Execute. A failed unlink is NOT a successful deletion or a metadata update.
template<class RemoveFile>
inline Result Execute(const vector<string> &planned, RemoveFile removeFile) {
  Result out;
  std::set<string> seen;
  for (const auto &file : planned) {
    if (!seen.insert(file).second) continue;
    if (!SafeCbzBasename(file) || !removeFile(file)) ++out.failed;
    else out.removed.push_back(file);
  }
  return out;
}

// Logical file bytes (not FAT cluster allocation). Unknown sizes remain
// unknown; neither overflow nor a missing file can inflate the displayed sum.
struct SizeEstimate {
  uint64_t bytes = 0;
  bool complete = true;
  void Add(uint64_t n, bool known) {
    if (!known || n > std::numeric_limits<uint64_t>::max() - bytes) {
      complete = false;
      return;
    }
    bytes += n;
  }
};

template<class ReadSize>
inline SizeEstimate Measure(const vector<string> &planned, ReadSize readSize) {
  SizeEstimate out;
  std::set<string> seen;
  for (const auto &file : planned) {
    if (!seen.insert(file).second) continue;
    uint64_t bytes = 0;
    const bool known = SafeCbzBasename(file) && readSize(file, bytes);
    out.Add(bytes, known);
  }
  return out;
}

// Count only successfully unlinked files, measured immediately before unlink;
// failed deletions do not contribute to the total or update the library.
struct MeasuredResult {
  Result result;
  SizeEstimate size;
};
template<class ReadSize, class RemoveFile>
inline MeasuredResult ExecuteMeasured(const vector<string> &planned,
                                     ReadSize readSize, RemoveFile removeFile) {
  MeasuredResult out;
  out.result = Execute(planned, [&](const string &file){
    uint64_t bytes = 0;
    const bool known = readSize(file, bytes);
    if (!removeFile(file)) return false;
    out.size.Add(bytes, known);
    return true;
  });
  return out;
}

struct HistoryEntry {
  string key;     // source URL if verified, otherwise existing local filename
  string local;   // only a currently present, safe local file can be opened
};

// The historical read is retained even after deleting a linked CBZ. A missing
// standalone file is not a clickable ghost; its raw history/page marker stays
// on disk and becomes usable again if that CBZ is restored. No URL invented.
template<class Exists, class Owner, class IsSeries>
inline HistoryEntry ProjectHistory(const string &entry, Exists exists,
                                   Owner owner, IsSeries isSeries) {
  if (isSeries(entry)) return {entry, ""};
  if (!SafeCbzBasename(entry)) return {};
  const string parent = owner(entry);
  const bool online = isSeries(parent);
  if (exists(entry)) return {online ? parent : entry, entry};
  if (online) return {parent, ""};
  return {};
}

// D records and their chapter URLs are parallel arrays. Remove only matching
// pairs, preserve original order and all other fields (including empty works).
// Rebuild the pairs instead of misaligning metadata on a partial failure.
template<class ShouldRemove>
inline bool DetachDownloads(uid::Library &library, ShouldRemove shouldRemove) {
  bool changed = false;
  for (auto &item : library.works) {
    auto &work = item.second;
    size_t dst = 0;
    const size_t count = work.downloads.size();
    for (size_t i = 0; i < count; ++i) {
      if (shouldRemove(work.downloads[i])) { changed = true; continue; }
      if (dst != i) {
        work.downloads[dst] = std::move(work.downloads[i]);
        if (dst < work.downloadUrls.size()) {
          if (i < work.downloadUrls.size())
            work.downloadUrls[dst] = std::move(work.downloadUrls[i]);
          else work.downloadUrls[dst].clear();
        }
      }
      ++dst;
    }
    if (dst != count) {
      work.downloads.resize(dst);
      if (work.downloadUrls.size() > dst) work.downloadUrls.resize(dst);
    }
  }
  return changed;
}

inline bool DetachRemoved(uid::Library &library, const vector<string> &removed) {
  return DetachDownloads(library, [&](const string &name) {
    return std::find(removed.begin(), removed.end(), name) != removed.end();
  });
}

// The on-disk files are authoritative for availability. Only reconcile after
// an error-free, fresh directory scan; do not infer deletion on an unreadable
// SD. This also repairs a power loss between unlink and saving libraryV2.
inline bool ReconcileAvailability(uid::Library &library,
                                  const vector<string> &present, bool complete) {
  if (!complete) return false;
  const std::set<string> files(present.begin(), present.end());
  return DetachDownloads(library, [&](const string &name) {
    return SafeCbzBasename(name) && files.count(name) == 0;
  });
}

} } // namespace m3::sddelete
