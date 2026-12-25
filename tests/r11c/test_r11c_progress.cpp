// R11C-DOWNLOAD-FINAL P1 progress regressions (pure header only).
// Verifies: individual bar = current chapter; global bar = cumulative queue
// progress; global never resets on chapter change, retries or failures;
// retries never duplicate progress; failed chapters are never counted as
// completed; completed/failed/pending counts are coherent; cancel/resume keep
// the state consistent.
#include "shared/multidownload_utils.h"

#include <cstdio>
#include <cstdlib>

static int failures = 0;
static void expect(bool condition, const char *what) {
  if (!condition) {
    std::printf("FAIL %s\n", what);
    ++failures;
  }
}

using multidownload::ProgressState;

int main() {
  // 1. Global bar accumulates across 3 successful chapters and never resets.
  {
    ProgressState p;
    p.Reset(3);
    expect(p.GlobalPercent() == 0 && p.Pending() == 3, "queue start at 0%");
    p.BeginChapter();
    p.SetChapterPercent(50);
    expect(p.chapterPercent == 50 && p.GlobalPercent() == 16, "ch1 50% -> global 16%");
    p.SetChapterPercent(100);
    expect(p.GlobalPercent() == 33, "ch1 100% -> global 33%");
    const int afterCh1 = p.GlobalPercent();
    p.CompleteChapter(false);
    expect(p.completed == 1 && p.Pending() == 2, "ch1 completed, 2 pending");
    p.BeginChapter();
    expect(p.chapterPercent == 0, "ch2 individual bar starts at 0");
    expect(p.GlobalPercent() == afterCh1, "ch2 start keeps global progress");
    p.SetChapterPercent(0);
    expect(p.GlobalPercent() >= afterCh1, "global never drops at chapter change");
    p.SetChapterPercent(50);
    expect(p.GlobalPercent() == 50, "ch2 50% -> global 50%");
    p.CompleteChapter(false);
    expect(p.GlobalPercent() == 66, "ch2 completed -> global 66%");
    p.BeginChapter();
    expect(p.GlobalPercent() == 66, "ch3 start keeps 66%");
    p.SetChapterPercent(100);
    expect(p.GlobalPercent() == 100, "ch3 100% -> global 100%");
    p.CompleteChapter(false);
    expect(p.completed == 3 && p.failed == 0 && p.Pending() == 0, "all done");
    expect(p.GlobalPercent() == 100, "queue finished at 100%");
    expect(p.Valid(), "state valid across full queue");
  }

  // 2. Retries: individual bar restarts, global never drops nor double-counts.
  {
    ProgressState p;
    p.Reset(2);
    p.BeginChapter();
    p.SetChapterPercent(60);
    const int beforeRetry = p.GlobalPercent(); // (0*100+60)/2 = 30
    expect(beforeRetry == 30, "attempt 1 at 60% -> global 30%");
    // Retry of the same chapter: percent goes back to 0 and climbs again.
    p.SetChapterPercent(0);
    expect(p.chapterPercent == 0, "retry individual bar restarts");
    expect(p.GlobalPercent() == 30, "retry does not reset global bar");
    p.SetChapterPercent(60);
    expect(p.GlobalPercent() == 30, "retry reaching 60% does not duplicate progress");
    p.SetChapterPercent(100);
    expect(p.GlobalPercent() == 50, "chapter contributes exactly one chapter");
    p.CompleteChapter(false);
    expect(p.completed == 1 && p.GlobalPercent() == 50, "retry counted once");
    expect(p.Valid(), "state valid after retries");
  }

  // 3. Failed chapters: not counted as completed, tracked as failed, global
  //    keeps moving forward and pending shrinks.
  {
    ProgressState p;
    p.Reset(3);
    p.BeginChapter();
    p.SetChapterPercent(30);
    const int beforeFail = p.GlobalPercent(); // 10
    p.FailChapter();
    expect(p.completed == 0 && p.failed == 1, "failure increments failed only");
    expect(p.Pending() == 2, "failed chapter no longer pending");
    expect(p.GlobalPercent() >= beforeFail, "global never drops after failure");
    expect(p.GlobalPercent() == 33, "failed chapter advances processed count");
    p.BeginChapter();
    expect(p.chapterPercent == 0, "next chapter individual bar starts at 0");
    expect(p.GlobalPercent() >= 33, "next chapter after failure does not reset global");
    p.SetChapterPercent(50);
    expect(p.GlobalPercent() == 50, "next chapter progress continues from failure");
    p.CompleteChapter(false);
    expect(p.completed == 1 && p.failed == 1 && p.Pending() == 1, "mixed counts coherent");
    expect(p.Valid(), "state valid with failures");
    p.BeginChapter();
    p.CompleteChapter(false);
    expect(p.completed == 2 && p.failed == 1 && p.Pending() == 0, "queue end counts");
    expect(p.GlobalPercent() == 100, "queue end reaches 100%");
  }

  // 4. Skipped (already downloaded) chapters count as completed and skipped.
  {
    ProgressState p;
    p.Reset(2);
    p.CompleteChapter(true);
    expect(p.completed == 1 && p.skipped == 1 && p.Pending() == 1, "skip counted as done");
    expect(p.GlobalPercent() == 50, "skip advances global progress");
    p.Valid() ? (void)0 : (void)0;
    expect(p.Valid(), "state valid with skipped");
  }

  // 5. Cancel and resume coherence: cancelled chapter is pending, not failed.
  {
    ProgressState p;
    p.Reset(3);
    p.BeginChapter();
    p.SetChapterPercent(70);
    const int cancelledAt = p.GlobalPercent(); // 23
    p.CancelChapter();
    expect(p.completed == 0 && p.failed == 0, "cancel is neither completed nor failed");
    expect(p.Pending() == 3, "cancelled chapter stays pending for resume");
    expect(p.GlobalPercent() >= cancelledAt, "cancel keeps global coherent");
    expect(p.Valid(), "state valid after cancel");
    // Resume: the interrupted queue restarts with the remaining chapters.
    ProgressState resumed;
    resumed.Reset(3);
    expect(resumed.GlobalPercent() == 0 && resumed.Pending() == 3,
           "resumed queue starts coherent");
    resumed.BeginChapter();
    resumed.SetChapterPercent(100);
    expect(resumed.GlobalPercent() == 33, "resumed chapter progresses normally");
    resumed.CompleteChapter(false);
    expect(resumed.completed == 1 && resumed.Pending() == 2, "resume completes first chapter");
    expect(resumed.Valid(), "resumed state valid");
  }

  // 6. Clamping, zero total, invalid percents and out-of-order updates.
  {
    ProgressState z;
    z.Reset(0);
    z.BeginChapter();
    z.SetChapterPercent(50);
    expect(z.GlobalPercent() == 0, "zero total stays at 0%");
    expect(z.Pending() == 0, "zero total has no pending");
    ProgressState p;
    p.Reset(2);
    p.BeginChapter();
    p.SetChapterPercent(-50);
    expect(p.chapterPercent == 0 && p.GlobalPercent() == 0, "negative percent clamped");
    p.SetChapterPercent(500);
    expect(p.chapterPercent == 100 && p.GlobalPercent() == 50, "huge percent clamped");
    p.SetChapterPercent(20);
    expect(p.GlobalPercent() >= 50, "global high-water never decreases");
    expect(p.Valid(), "clamping state valid");
  }

  // 7. Existing GlobalPercent helper keeps its documented arithmetic.
  {
    expect(multidownload::GlobalPercent(0, 50, 2) == 25, "legacy global half chapter");
    expect(multidownload::GlobalPercent(1, 50, 2) == 75, "legacy global second chapter");
    expect(multidownload::GlobalPercent(2, 100, 2) == 100, "legacy global finished");
    expect(multidownload::GlobalPercent(0, 0, 0) == 0, "legacy global zero total");
  }

  if (failures == 0)
    std::printf("PASS: R11C P1 progress checks OK\n");
  else
    std::printf("FAIL: %d progress checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
