#pragma once

#include "book/book.h"
#include "formats/cbz/cbz_state.h"

enum class CbzPreloadPumpResult {
  Idle = 0,
  Submitted,
  Integrated,
};

bool RetainOnlineWorker20(Book::CbzState *state);
void InitCbzWorker(Book::CbzState *cbz_state);
void SignalCbzWorkerShutdown(Book::CbzState *cbz_state);
void ShutdownCbzWorker(Book::CbzState *cbz_state);
CbzPreloadPumpResult PumpCbzPreloadWorker(Book::CbzState *cbz_state,
                                          int current_page);

// R09-BOOKVIEW: decode one page synchronously into a caller-owned slot. Used
// only when background workers are disabled (the current offline build), so
// the second screen of a pair still loads without a worker thread.
bool LoadCbzBookViewPartner(Book::CbzState *cbz_state, int page,
                            Book::CbzState::AdjacentSlot *out);

// R09-OPT-FINAL: decode one speculative page synchronously into a slot for
// offline Book View / Dual Screen prefetch. Uses the same target geometry and
// filters as the real presentation so a prefetched bitmap is reused as-is.
// A decode failure is latched once (failed_page) to avoid retry loops.
bool LoadCbzOfflinePrefetchSlot(Book::CbzState *cbz_state, int page,
                                Book::CbzState::AdjacentSlot *out);

void TraceOpening15(int page,int ready);
void TraceCbzDraw13(int page,bool ready);
