#!/usr/bin/env python3
"""R08F-FINAL post-fix static contracts (F1-F5) and optional fa243bf6 logs.

Pre-fix assertions live untouched in tests/opencode_r08f2c/check_contracts.py
as historical evidence. This script checks the corrected state.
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


manga = read("source/manga.cpp")
online = read("source/shared/manga_online.cpp")
pred = read("include/manga_prediction.inc")
opts = read("include/manga_reader_options.h")
views = read("source/app/app_views.cpp")
writer = read("include/manga_persist_writer.h")
lifecycle = read("source/app/app_lifecycle.cpp")
loop = read("source/app/main_loop_controller.cpp")
home = read("include/manga_home.inc")

# Version R08F-FINAL consistent across build metadata and user-visible strings.
ver = read("include/app/version.h")
mk = read("Makefile")
if '0.2.0-R08F-FINAL' not in ver or 'BUILD_NAME' not in ver or 'RELEASE_NOTES_SHORT' not in ver:
    errors.append("version.h is not 0.2.0-R08F-FINAL")
if '0.2.0-R08F-FINAL' not in mk:
    errors.append("Makefile is not 0.2.0-R08F-FINAL")
for name, text in (("manga.cpp", manga), ("manga_online.cpp", online),
                   ("manga_ui.inc", read("include/manga_ui.inc"))):
    if '0.2.0-R08F-FINAL' not in text:
        errors.append(f"{name} missing 0.2.0-R08F-FINAL")
    if '0.2.0-R08F2C-FREEBUFF' in text:
        errors.append(f"{name} still contains R08F2C version")
notes.append("version: 0.2.0-R08F-FINAL in version.h, Makefile, UA and UI")

# F1: adopted-transfer failure re-enters cache/inflight19 acquisition.
fb = online.find("audit19::httpf(\"prediction_fallback")
net = online.find("if(!InitNetwork())return false;", fb if fb >= 0 else 0)
if fb < 0 or net < 0:
    errors.append("F1 prediction_fallback/network anchor missing")
else:
    between = online[fb:net]
    if "inflight.acquire" not in online:
        errors.append("F1 inflight.acquire missing")
    if "continue;" not in between or "allowAdopted=false" not in between:
        errors.append("F1 fallback does not re-enter acquisition loop")
    if "curl_easy_perform" in between:
        errors.append("F1 fallback still goes directly to network")
if "claimed=nullptr;" not in online:
    errors.append("F1 claimed pointer not cleared after FinishAdopted")
if "if(adopted)return true;" not in online:
    errors.append("F1 FinishAdopted result handling changed")
notes.append("F1: fallback clears claimed, disables adopted reclaim and re-enters cache/inflight acquisition")

# F2: dropped predictions recorded as explicit cancellation, no double count.
cancel = pred[pred.find("void cancelRequest"):pred.find("void clear(")]
for needle in ("inFlight&&!recorded", "manga_net::RecordHttp", "/*cancelled: voluntary drop",
               "inFlight=false;recorded=false;", "inFlight=true;recorded=false;"):
    if needle not in pred:
        errors.append(f"F2 missing {needle}")
if "inFlight=false;recorded=false;" not in cancel:
    errors.append("F2 cancelRequest flag cleanup missing")
if pred.count("inFlight=true;recorded=false;") < 2:
    errors.append("F2 start/re-add flag setup incomplete")
notes.append("F2: inFlight/recorded flags guard one RecordHttp per request with cancelled=true")

# F3: unchanged semantic progress does not advance stamp or rewrite progressV2.
if "buildLogicalRecord15" not in manga or "skipped=unchanged save_ms=0" not in manga:
    errors.append("F3 unchanged-progress skip missing")
if "oldStamp" not in manga or "chapterUrl==r.chapterUrl" not in manga:
    errors.append("F3 semantic field comparison missing")
if "if(!changed){" not in manga or "return true;" not in manga[manga.find("recordLogical"):manga.find("recordLogical") + 2200]:
    errors.append("F3 unchanged path does not return before save")
notes.append("F3: semantic comparison except stamp; unchanged returns skipped=unchanged save_ms=0")

# F4: single deferred writer; atomicReplace durability unchanged; drain hooks.
if "writeSyncedText(otmp" not in manga or "writeSyncedText(tmp" not in manga or "fsync(fileno(f))" not in manga:
    errors.append("F4 atomicReplace double sync/fsync contract changed")
if "if(callback)callback();" not in opts or "if(mark)mark();" not in opts:
    errors.append("F4 finishReturn ordering changed")
if "deferReturnPersist15" not in manga or "submitReturn(std::move(job))" not in manga:
    errors.append("F4 deferred return submission missing")
if "persistShutdownMain" not in manga or "persistDrainAllMain(false)" not in manga:
    errors.append("F4 drain points missing")
ex = manga[manga.find("static bool persistExecutor15"):manga.find("static manga_persist::Writer &persistWriter15")]
for forbidden in ("memo04", "sharedProgCache", "sharedProgLastText", "pageIndexPersisted05", "audit19::"):
    if forbidden in ex:
        errors.append(f"F4 worker executor touches main container: {forbidden}")
for needle in ("MangaStop15(){m3::persistBeforeShutdown15();", "drainReturn", "shutdown(std::vector"):
    if needle not in manga + writer:
        errors.append(f"F4 missing {needle}")
if "MangaDrainPersist15" not in lifecycle or "MangaDrainPersist15" not in loop:
    errors.append("F4 shutdown/suspend drain hooks missing")
if "persistPollMain();" not in home:
    errors.append("F4 menu result poll missing")
notes.append("F4: deferred return writer with pure executor, FIFO, drain before open/shutdown/suspend")

# F5: page-index cache write deferred after Prepare; skip/trim/TTL preserved.
idx_start = manga.find("const string idxKey=parent")
idx_end = manga.find("const bool predReady", idx_start)
idx_block = manga[idx_start:idx_end] if idx_start >= 0 else ""
if "persistEnqueueIndex15(idxKey,parent,chapter,urls);" not in idx_block:
    errors.append("F5 deferred index enqueue missing")
if "savePageIndex05(parent,chapter,urls);" in idx_block[:idx_block.find("manga_online::Prepare") if "manga_online::Prepare" in idx_block else len(idx_block)]:
    errors.append("F5 savePageIndex05 still before Prepare")
if "samePageIndexOnDisk05" not in manga or "trimPageIndex05Pure" not in manga:
    errors.append("F5 disk skip/trim semantics missing")
if "savePageIndex05(Parent" in idx_block:
    errors.append("F5 unexpected direct index save")
if "for (size_t i = 0; i < jobs_.size(); ++i)" not in writer or "jobs_[i].kind != Kind::Index" not in writer:
    errors.append("F5 index job coalescing missing in writer")
notes.append("F5: index_save compare/log before Prepare, deferred enqueue after Prepare, coalesced worker write")

# Shared invariants: no TLS weakening, no removal of old recovery model strings.
for path, text in (("manga.cpp", manga), ("manga_online.cpp", online),
                   ("manga_prediction.inc", pred)):
    if "CURLOPT_SSL_VERIFYPEER,0L" in text or "CURLOPT_SSL_VERIFYHOST,0L" in text:
        errors.append(f"TLS verification disabled in {path}")
if "progressPath()+\".old\"" not in manga or ".corrupt" not in manga:
    errors.append("progress recovery backup/corrupt preservation missing")

# Optional physical fa243bf6 extraction (historical evidence, same numbers).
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
        exits = [int(m.group(1)) for m in re.finditer(r"stage=r05_exit .*?start_ms=(\d+)", text)]
        marks = [int(m.group(1)) for m in re.finditer(r"stage=r05_bookmark .*?ms=(\d+)", text)]
        if len(exits) != 3 or marks != [1784, 0, 0]:
            errors.append(f"unexpected fa243bf6 exits/bookmarks: exits={exits} marks={marks}")
        start_ms = int(re.search(r"start_ms=(\d+)", session[0]).group(1))
        close_line = next((l for l in reversed(session) if "stage=close_session" in l), "")
        elapsed_ms = int(re.search(r"elapsed_ms=(\d+)", close_line).group(1)) if close_line else 0
        win_hi = start_ms + elapsed_ms + 12000
        progress = []
        for l in http:
            m = re.search(r"progress_save .*?persisted=(\d+) save_ms=(\d+) t_ms=(\d+)", l)
            if m and start_ms <= int(m.group(3)) <= win_hi:
                progress.append((int(m.group(2)), int(m.group(1)), int(m.group(3))))
        if [p[0] for p in progress] != [1761, 1763, 1760]:
            errors.append(f"unexpected fa243bf6 progress timings: {progress}")
        if len(progress) == 3 and len(exits) == 3:
            stalls = [progress[i][2] - exits[i] for i in range(3)]
            if stalls != [4391, 2021, 2011]:
                errors.append(f"unexpected fa243bf6 stalls: {stalls}")
            notes.append(f"fa243bf6 historical return stalls = {stalls} ms; marks={marks}; progress_save={[p[0] for p in progress]}")
        if "stage=request_drop page=-1 url_id=8715f3a4 reason=detached" not in text:
            errors.append("expected dropped adjacent request not found in fa243bf6")

if errors:
    for e in errors:
        print("FAIL:", e)
    sys.exit(1)
for n in notes:
    print("INFO:", n)
print("PASS R08F-FINAL post-fix static contracts (F1-F5 + version + invariants)")
