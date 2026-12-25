#!/usr/bin/env python3
"""R08F2C OPENCODE static and log-contract checks (no network, no build).

Usage:
  python3 tests/opencode_r08f2c/check_contracts.py [ROOT] [LOGS_DIR]

LOGS_DIR must contain r07.log and r07_http.log extracted from
Manga3DS-R08F2C-hardware-20261224-144333.tar.gz. If omitted, only static
contracts run; the source findings do not depend on log availability.
"""
import pathlib
import re
import sys

root = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(__file__).resolve().parents[2]
logs = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else None
errors = []
notes = []


def read(path):
    p = root / path
    if not p.exists():
        errors.append(f"missing {path}")
        return ""
    return p.read_text(errors="replace")


# --- P1: synchronous return persistence path -------------------------------
manga = read("source/manga.cpp")
opts = read("include/manga_reader_options.h")
views = read("source/app/app_views.cpp")

atomic = manga[manga.find("static bool atomicReplace"):manga.find("List load(")]
if "writeSyncedText(tmp" not in atomic or "writeSyncedText(otmp" not in atomic:
    errors.append("atomicReplace no longer shows two synchronous temp writes")
if "fsync(fileno(f))" not in manga:
    errors.append("writeSyncedText fsync contract not found")
if "if(callback)callback();" not in opts or "if(mark)mark();" not in opts:
    errors.append("finishReturn ordering changed (expected afterPaint then saveMark)")
if opts.find("if(callback)callback();") > opts.find("if(mark)mark();"):
    errors.append("finishReturn invokes saveMark before afterPaint")
if "App::GetInstance()->PersistPrefs();" not in views or "exitState.afterPaint=[]" not in views:
    errors.append("ShowLibraryView afterPaint PersistPrefs contract not found")
save_mark = manga[manga.find("manga_reader::options().saveMark=[]()"):manga.find("}else{", manga.find("manga_reader::options().saveMark=[]()"))]
if "save(key,mark)" not in save_mark or "recordLogical(" not in save_mark:
    errors.append("saveMark no longer serializes bookmark save then recordLogical")
if "saveSharedProgress()" not in manga or "atomicReplace(progressPath(),text)" not in manga:
    errors.append("recordLogical/saveSharedProgress atomicReplace contract not found")
notes.append("P1 static: afterPaint->PersistPrefs, then saveMark->save(page)+recordLogical->atomicReplace(progressV2); atomicReplace writes .new and .old with fsync")

# --- P1/open: synchronous index cache write before Prepare/first page -------
idx_start = manga.find("const string idxKey=parent")
idx_block = manga[idx_start:manga.find("const bool predReady", idx_start)] if idx_start >= 0 else ""
save_idx = manga.find("if(needsSave&&!already)savePageIndex05(parent,chapter,urls);")
prepare_idx = manga.find("manga_online::Prepare(file,chapter,urls);", save_idx if save_idx >= 0 else 0)
if save_idx < 0 or "savePageIndex05(parent,chapter,urls)" not in idx_block:
    errors.append("index_save synchronous savePageIndex05 contract not found")
if prepare_idx < 0 or save_idx > prepare_idx:
    errors.append("index_save is no longer before Prepare() (fix may already be applied)")
if "samePageIndexOnDisk05" not in manga or "trimPageIndex05()" not in manga:
    errors.append("index cache skip/trim implementation changed")
notes.append("P1 static: savePageIndex05() is called synchronously before manga_online::Prepare() and first-page adoption/read")

# --- P2: fallback path skips inflight19 dedup acquisition -------------------
online = read("source/shared/manga_online.cpp")
fallback_at = online.find("prediction_fallback")
inflight_at = online.find("inflight.acquire();")
using_at = online.find("if(!InitNetwork())return false;", fallback_at if fallback_at >= 0 else 0)
if fallback_at < 0 or using_at < 0:
    errors.append("prediction_fallback/network fallback anchor not found")
else:
    between = online[fallback_at:using_at]
    if "inflight.acquire" in between:
        errors.append("inflight guard now acquired in fallback (fix may already be applied)")
    if "if(claimed)" not in online[:fallback_at] or "FinishAdopted(claimed" not in online[:fallback_at]:
        errors.append("claimed adopted-transfer fallback block changed")
if online.find("inflight.acquire();") > fallback_at:
    errors.append("unexpected inflight acquire ordering")
notes.append("P2 static: FinishAdopted failure falls through to InitNetwork without inflight.acquire; waiters can start a duplicate download")

# Direct API concurrency test is the authoritative reproduction for this P2.

# --- P3 telemetry caveat: Adjacent15 request_drop is never recorded ----------
pred = read("include/manga_prediction.inc")
cancel_block = pred[pred.find("void cancelRequest"):pred.find("void clear(")]
if "request_drop" not in cancel_block:
    errors.append("prediction request_drop not found")
if "RecordHttp" in cancel_block:
    errors.append("request_drop now records HTTP metrics (caveat may be fixed)")
if pred.find("manga_net::RecordHttp") > pred.find("bool poll(string &url,string &html)"):
    notes.append("P3 static: dropped prediction requests (curl_multi_remove_handle) emit request_drop but no RecordHttp cancel metric")

# --- Physical R08F2C session fa243bf6 contract (optional logs) ---------------
if logs is not None:
    r07 = (logs / "r07.log").read_text(errors="replace").splitlines()
    http = (logs / "r07_http.log").read_text(errors="replace").splitlines()
    start = next((i for i, l in enumerate(r07) if "session=fa243bf6" in l), -1)
    if start < 0:
        errors.append("session fa243bf6 not found in r07.log")
    else:
        session = r07[start:]
        text = "\n".join(session)
        if "build=0.2.0-R08F2C-FREEBUFF" not in session[0]:
            errors.append("session fa243bf6 is not R08F2C-FREEBUFF")
        # Index cache writes on opening critical path: 1455 ms, 1458 ms, skipped=1 (0 ms).
        index_vals = [(int(m.group(1)), int(m.group(2)))
                      for m in re.finditer(r"stage=index_save .*?ms=(\d+) skipped=(\d+)", text)]
        if index_vals != [(1455, 0), (1458, 0), (0, 1)]:
            errors.append(f"unexpected index_save sequence in fa243bf6: {index_vals}")
        first_pages = [int(m.group(1)) for m in re.finditer(r"stage=draw .*?first_page_ms=(\d+)", text)]
        if first_pages != [9175, 6199, 3022]:
            errors.append(f"unexpected first_page_ms sequence in fa243bf6: {first_pages}")
        exits = [int(m.group(1)) for m in re.finditer(r"stage=r05_exit .*?start_ms=(\d+)", text)]
        marks = [int(m.group(1)) for m in re.finditer(r"stage=r05_bookmark .*?ms=(\d+)", text)]
        if len(exits) != 3 or marks != [1784, 0, 0]:
            errors.append(f"unexpected exits/bookmarks: exits={exits} marks={marks}")

        # Correlate progress_save completion t_ms within this session's time window.
        start_ms = int(re.search(r"start_ms=(\d+)", session[0]).group(1))
        close_line = next((l for l in reversed(session) if "stage=close_session" in l), "")
        elapsed_ms = int(re.search(r"elapsed_ms=(\d+)", close_line).group(1)) if close_line else 0
        win_hi = start_ms + elapsed_ms + 12000
        progress = []
        for l in http:
            m = re.search(r"progress_save .*?persisted=(\d+) save_ms=(\d+) t_ms=(\d+)", l)
            if m and start_ms <= int(m.group(3)) <= win_hi:
                progress.append((int(m.group(2)), int(m.group(1)), int(m.group(3))))
        if [p[0] for p in progress] != [1761, 1763, 1760] or [p[1] for p in progress] != [1, 1, 1]:
            errors.append(f"unexpected progress_save timings in fa243bf6: {progress}")
        if len(progress) == 3 and len(exits) == 3:
            stalls = [progress[i][2] - exits[i] for i in range(3)]
            if stalls != [4391, 2021, 2011]:
                errors.append(f"unexpected return stall (r05_exit->progress_save): {stalls}")
            notes.append(f"R08F2C fa243bf6: return stall r05_exit->progress_save completion = {stalls} ms; local bookmark ms={marks}, shared progress save_ms={[p[0] for p in progress]}")
        notes.append(f"R08F2C fa243bf6: index_save ms/skipped={index_vals}; first_page_ms={first_pages}")
        if "stage=request_drop page=-1 url_id=8715f3a4 reason=detached" not in text:
            errors.append("expected dropped adjacent request not found in fa243bf6")
        if "scope=session_end req=5 " not in "\n".join(http):
            errors.append("expected R08F2C session_end summary not found")

if errors:
    for e in errors:
        print("FAIL:", e)
    sys.exit(1)
for n in notes:
    print("INFO:", n)
print("PASS R08F2C OPENCODE static/log contracts")
