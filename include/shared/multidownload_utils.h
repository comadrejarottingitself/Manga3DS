// R10-MULTIDOWNLOAD: pure selection, queue, space and retry rules shared by
// the chapter grid UI and the sequential download manager. No 3DS runtime.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <algorithm>
#include <string>
#include <vector>

namespace multidownload {

static const int kMaxChapterAttempts = 3; // 1 initial attempt + 2 retries
static const uint64_t kSpaceReserveBytes = 8ull * 1024ull * 1024ull;
static const uint64_t kEstimatedChapterBytes = 8ull * 1024ull * 1024ull;
static const int kMaxQueueItems = 300;

struct QueueItem {
  std::string parent;
  std::string chapter;
};

inline bool ValidQueueItem(const QueueItem &item) {
  if (item.parent.empty() || item.chapter.empty())
    return false;
  if (item.parent.size() > 1024 || item.chapter.size() > 1024)
    return false;
  if (item.parent.compare(0, 8, "https://") != 0 ||
      item.chapter.compare(0, 8, "https://") != 0)
    return false;
  return item.parent.find_first_of("\r\n\t") == std::string::npos &&
         item.chapter.find_first_of("\r\n\t") == std::string::npos;
}

// Selection state for the chapter grid. Indices always map to the current
// chapter list; downloaded chapters are tracked separately so "select pending"
// can skip them without losing an existing selection.
class Selection {
 public:
  void Reset(int count) {
    marks_.assign((size_t)std::max(0, count), 0);
    anchor_ = -1;
    count_ = 0;
    ++revision_;
  }
  int Total() const { return (int)marks_.size(); }
  int Count() const { return count_; }
  uint64_t Revision() const { return revision_; }
  bool Selected(int index) const {
    return index >= 0 && index < (int)marks_.size() &&
           marks_[(size_t)index] != 0;
  }
  void Toggle(int index) {
    if (index < 0 || index >= (int)marks_.size())
      return;
    auto &mark = marks_[(size_t)index];
    count_ += mark ? -1 : 1;
    mark = mark ? 0 : 1;
    ++revision_;
  }
  void Select(int index) {
    if (index < 0 || index >= (int)marks_.size())
      return;
    auto &mark = marks_[(size_t)index];
    if (!mark) { mark = 1; ++count_; ++revision_; }
  }
  void Clear() {
    std::fill(marks_.begin(), marks_.end(), (uint8_t)0);
    anchor_ = -1;
    count_ = 0;
    ++revision_;
  }
  // Select every chapter that is not already downloaded. Existing marks on
  // downloaded chapters are also cleared: a downloaded chapter must never be
  // queued again by "select all pending".
  void SelectAllPending(const std::vector<uint8_t> &downloaded) {
    count_ = 0;
    for (int i = 0; i < Total(); ++i) {
      const bool done = i < (int)downloaded.size() && downloaded[(size_t)i] != 0;
      marks_[(size_t)i] = done ? 0 : 1;
      if (!done) ++count_;
    }
    ++revision_;
  }
  // Inclusive interval; works both forward and backward. Invalid bounds are
  // ignored (never set a mark outside the chapter list).
  void SelectRange(int a, int b) {
    if (Total() <= 0)
      return;
    if (a < 0) a = 0;
    if (b < 0) b = 0;
    if (a >= Total()) a = Total() - 1;
    if (b >= Total()) b = Total() - 1;
    if (a > b)
      std::swap(a, b);
    for (int i = a; i <= b; ++i)
      Select(i);
  }
  void SetAnchor(int index) {
    if (index >= 0 && index < (int)marks_.size())
      anchor_ = index;
  }
  void ClearAnchor() { anchor_ = -1; }
  int Anchor() const { return anchor_; }
  bool HasAnchor() const { return anchor_ >= 0; }
  std::vector<int> Indices() const {
    std::vector<int> out;
    for (int i = 0; i < Total(); ++i)
      if (Selected(i))
        out.push_back(i);
    return out;
  }

 private:
  std::vector<uint8_t> marks_;
  int anchor_ = -1;
  int count_ = 0;
  uint64_t revision_ = 0;
};

// Next selected chapter that is not already downloaded at or after `from`.
inline int NextPending(const Selection &selection,
                       const std::vector<uint8_t> &downloaded, int from) {
  for (int i = std::max(0, from); i < selection.Total(); ++i) {
    const bool done = i < (int)downloaded.size() && downloaded[(size_t)i] != 0;
    if (selection.Selected(i) && !done)
      return i;
  }
  return -1;
}

// Confirm queue in chapter list order, skipping already downloaded chapters.
inline std::vector<int> BuildQueue(const Selection &selection,
                                   const std::vector<uint8_t> &downloaded,
                                   int maxItems = kMaxQueueItems) {
  std::vector<int> out;
  if (maxItems <= 0)
    return out;
  for (int i = 0; i < selection.Total(); ++i) {
    const bool done = i < (int)downloaded.size() && downloaded[(size_t)i] != 0;
    if (selection.Selected(i) && !done) {
      out.push_back(i);
      if ((int)out.size() >= maxItems)
        break;
    }
  }
  return out;
}

// Free-space policy: keep a reserve for the app and estimate one chapter per
// pending item. Unknown free space is handled by the caller (it proceeds and
// lets write errors abort the chapter safely).
inline bool HasSpaceForQueue(uint64_t freeBytes, int pending) {
  if (pending <= 0)
    return true;
  const uint64_t need =
      kSpaceReserveBytes + (uint64_t)pending * kEstimatedChapterBytes;
  return freeBytes >= need;
}

inline bool HasSpaceForChapter(uint64_t freeBytes) {
  return freeBytes >= kSpaceReserveBytes;
}

inline uint64_t QueueRequiredBytes(int pending) {
  if (pending <= 0)
    return kSpaceReserveBytes;
  return kSpaceReserveBytes + (uint64_t)pending * kEstimatedChapterBytes;
}

// Limited retry policy for transient chapter failures.
inline bool CanRetryChapter(int attemptsDone, bool cancelled) {
  if (cancelled)
    return false;
  return attemptsDone < kMaxChapterAttempts;
}

inline unsigned RetryDelayMs(int attemptsDone) {
  if (attemptsDone <= 0)
    return 0u;
  if (attemptsDone == 1)
    return 300u;
  return 800u;
}

// Global progress percent from completed chapters plus the current chapter's
// individual percent. Clamped to 0..100 and safe for total==0.
inline int GlobalPercent(int completed, int currentPercent, int total) {
  if (total <= 0)
    return 0;
  if (completed < 0) completed = 0;
  if (completed > total) completed = total;
  if (currentPercent < 0) currentPercent = 0;
  if (currentPercent > 100) currentPercent = 100;
  const int64_t value =
      ((int64_t)completed * 100 + (int64_t)currentPercent) / (int64_t)total;
  return (int)std::max<int64_t>(0, std::min<int64_t>(100, value));
}

// R11C-DOWNLOAD-FINAL: queue-wide progress state shared by the download
// manager and the host tests. Rules:
//  - individual percent: current chapter only (0..100).
//  - global percent: processed chapters (completed + skipped + failed) plus
//    the best percent reached in the current chapter; it never decreases when
//    the queue moves to the next chapter, on retries, or after a failure.
//  - retries do not double-count: the current chapter uses its high-water
//    percent, so a chapter can never contribute more than 100%.
//  - failed chapters are NOT counted as completed; they are tracked apart.
struct ProgressState {
  int total = 0;
  int completed = 0; // downloaded OK + skipped already-present chapters
  int skipped = 0;
  int failed = 0;
  int chapterPercent = 0;   // individual bar for the current chapter
  int chapterHighWater = 0; // best percent reached in the current chapter
  int globalHighWater = 0;  // global bar never decreases within this run

  void Reset(int totalChapters) {
    total = totalChapters > 0 ? totalChapters : 0;
    completed = 0;
    skipped = 0;
    failed = 0;
    chapterPercent = 0;
    chapterHighWater = 0;
    globalHighWater = 0;
  }
  int Processed() const { return completed + failed; }
  int Pending() const {
    const int p = total - completed - failed;
    return p > 0 ? p : 0;
  }
  int ComputedGlobalPercent() const {
    if (total <= 0) return 0;
    const int64_t processed = Processed();
    if (processed < 0) return 0;
    int64_t value =
        (processed * 100 + (int64_t)chapterHighWater) / (int64_t)total;
    if (value < 0) value = 0;
    if (value > 100) value = 100;
    return (int)value;
  }
  int GlobalPercent() const {
    const int c = ComputedGlobalPercent();
    return c > globalHighWater ? c : globalHighWater;
  }
  void ObserveGlobal() {
    const int c = ComputedGlobalPercent();
    if (c > globalHighWater) globalHighWater = c;
  }
  // New chapter starts: the individual bar restarts at 0, the global bar keeps
  // the progress of the chapters already processed.
  void BeginChapter() {
    chapterPercent = 0;
    chapterHighWater = 0;
    ObserveGlobal();
  }
  // Percent of the current attempt; the chapter keeps its high-water value so
  // a retry never moves the global bar backwards and never double-counts.
  void SetChapterPercent(int percent) {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    chapterPercent = percent;
    if (percent > chapterHighWater) chapterHighWater = percent;
    ObserveGlobal();
  }
  void CompleteChapter(bool wasSkipped) {
    ++completed;
    if (wasSkipped) ++skipped;
    chapterPercent = 0;
    chapterHighWater = 0;
    ObserveGlobal();
  }
  void FailChapter() {
    ++failed;
    chapterPercent = 0;
    chapterHighWater = 0;
    ObserveGlobal();
  }
  // Cancel: the current chapter is neither completed nor failed; the queue
  // keeps it as pending for resume.
  void CancelChapter() {
    chapterPercent = 0;
    chapterHighWater = 0;
    ObserveGlobal();
  }
  bool Valid() const {
    return total >= 0 && completed >= 0 && failed >= 0 &&
           completed + failed <= total &&
           chapterPercent >= 0 && chapterPercent <= 100 &&
           chapterHighWater >= chapterPercent && chapterHighWater <= 100 &&
           globalHighWater >= 0 && globalHighWater <= 100 &&
           skipped >= 0 && skipped <= completed;
  }
};

// Persistent interrupted queue: one "parent<TAB>chapter" line per item.
// URLs never contain raw tabs/newlines; invalid entries are dropped so a
// damaged queue file can never corrupt downloads or the library.
inline std::string EncodeQueue(const std::vector<QueueItem> &items) {
  std::string out;
  int written = 0;
  for (size_t i = 0; i < items.size() && written < kMaxQueueItems; ++i) {
    const QueueItem &item = items[i];
    if (!ValidQueueItem(item))
      continue;
    out += item.parent;
    out += '\t';
    out += item.chapter;
    out += '\n';
    ++written;
  }
  return out;
}

inline std::vector<QueueItem> DecodeQueue(const std::string &text) {
  std::vector<QueueItem> out;
  size_t pos = 0;
  while (pos < text.size() && (int)out.size() < kMaxQueueItems) {
    size_t end = text.find('\n', pos);
    if (end == std::string::npos)
      end = text.size();
    std::string line = text.substr(pos, end - pos);
    pos = end + 1;
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    const size_t tab = line.find('\t');
    if (tab == std::string::npos)
      continue;
    QueueItem item;
    item.parent = line.substr(0, tab);
    item.chapter = line.substr(tab + 1);
    if (!ValidQueueItem(item))
      continue;
    bool duplicate = false;
    for (size_t i = 0; i < out.size(); ++i) {
      if (out[i].parent == item.parent && out[i].chapter == item.chapter) {
        duplicate = true;
        break;
      }
    }
    if (!duplicate)
      out.push_back(item);
  }
  return out;
}

// A strict transaction for persistent queues. Legacy non-empty line format is
// still readable, but new empty queues have a valid explicit tombstone.
inline bool DecodeQueueStrict(const std::string&text,std::vector<QueueItem>&result){
 const size_t cap=(size_t)kMaxQueueItems*2050+32;if(text.empty()||text.size()>cap)return false;
 size_t pos=text.compare(0,10,"M3QUEUE\t1\n")==0?10:0;std::vector<QueueItem> tmp;
 while(pos<text.size()){size_t end=text.find('\n',pos);if(end==std::string::npos||end-pos>2050||tmp.size()>=(size_t)kMaxQueueItems)return false;std::string line=text.substr(pos,end-pos);pos=end+1;if(!line.empty()&&line.back()=='\r')line.pop_back();size_t tab=line.find('\t');if(tab==std::string::npos||line.find('\t',tab+1)!=std::string::npos)return false;QueueItem item={line.substr(0,tab),line.substr(tab+1)};if(!ValidQueueItem(item)||item.parent.find(' ')!=std::string::npos||item.chapter.find(' ')!=std::string::npos)return false;for(const auto&e:tmp)if(e.parent==item.parent&&e.chapter==item.chapter)return false;tmp.push_back(item);}
 result=std::move(tmp);return true;
}
inline bool ReplaceParentStrict(const std::vector<QueueItem>&current,const std::string&parent,const std::vector<QueueItem>&remaining,std::vector<QueueItem>&out){std::vector<QueueItem> next;for(auto&r:current)if(r.parent!=parent)next.push_back(r);for(auto&r:remaining){if(r.parent!=parent||!ValidQueueItem(r))return false;next.push_back(r);}if(next.size()>(size_t)kMaxQueueItems)return false;std::string text="M3QUEUE\t1\n"+EncodeQueue(next);std::vector<QueueItem> parsed;if(!DecodeQueueStrict(text,parsed)||parsed.size()!=next.size())return false;out=std::move(parsed);return true;}

} // namespace multidownload
