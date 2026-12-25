#!/usr/bin/env python3
"""R08F2C static source/contract checks (no runtime, no network)."""
import pathlib
import re
import sys

root = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(".")
errors = []

def read(rel):
    p = root / rel
    if not p.exists():
        errors.append(f"missing {rel}")
        return ""
    return p.read_text(errors="replace")

ver = read("include/app/version.h")
mk = read("Makefile")
m = re.search(r'#define BUILD_NAME "([^"]+)"', ver)
build = m.group(1) if m else ""
for needle in (build, "BUILD_NAME", "RELEASE_NOTES_SHORT"):
    if not needle or needle not in ver:
        errors.append(f"version.h missing {needle}")
if not build or build not in mk:
    errors.append("Makefile DEFAULT_APP_DESCRIPTION does not match version.h")

files = [
    "source/manga.cpp", "source/shared/manga_online.cpp",
    "include/manga_ui.inc", "include/manga_search_ui.inc",
    "include/manga_prediction.inc", "include/manga_net_metrics.h",
    "include/manga_audit19.h", "include/manga_home.inc",
]
sources = {p: read(p) for p in files}
for name, text in sources.items():
    if "0.2.0-R08F2B-FREEBUFF" in text:
        errors.append(f"{name} still contains R08F2B version string")

metrics = sources["include/manga_net_metrics.h"]
for needle in ("ReadDelta", "failures", "cancels", "bool cancelled = false", "deltaLock"):
    if needle not in metrics:
        errors.append(f"manga_net_metrics.h missing {needle}")
audit = sources["include/manga_audit19.h"]
for needle in ("scope=session_end", "cancel=%llu", "manga_net::Reset()"):
    if needle not in audit:
        errors.append(f"manga_audit19.h missing {needle}")
online = sources["source/shared/manga_online.cpp"]
for needle in ("scope=since_prev", "cancel=%llu", "CURLE_ABORTED_BY_CALLBACK"):
    if needle not in online:
        errors.append(f"manga_online.cpp missing {needle}")

# All RecordHttp call sites must pass the cancellation flag.
for path in ("source/manga.cpp", "source/shared/manga_online.cpp",
             "include/manga_ui.inc", "include/manga_search_ui.inc",
             "include/manga_prediction.inc"):
    text = sources[path]
    idx = 0
    while True:
        idx = text.find("manga_net::RecordHttp(", idx)
        if idx < 0:
            break
        end = text.find(");", idx)
        call = text[idx:end]
        if "CURLE_ABORTED_BY_CALLBACK" not in call:
            errors.append(f"{path}: RecordHttp call without cancel flag")
        idx = end + 1

# Logging toggle must reset the telemetry window; index skip must compare disk.
home = sources["include/manga_home.inc"]
if "manga_net::Reset()" not in home:
    errors.append("manga_home.inc does not reset metrics when logs are enabled")
manga = sources["source/manga.cpp"]
if "samePageIndexOnDisk05" not in manga or "already=samePageIndexOnDisk05" not in manga:
    errors.append("manga.cpp missing disk-compare index skip")
if "pageIndexPersisted05" not in manga or 'eventf("index_save"' not in manga:
    errors.append("manga.cpp missing page index instrumentation")

# InManga POST persistent body; prediction debounce; six providers; TLS invariants.
search = sources["include/manga_search_ui.inc"]
if "CURLOPT_POSTFIELDS,ch.postBody.c_str()" not in search:
    errors.append("InManga POST body not stored in ch.postBody")
pred = sources["include/manga_prediction.inc"]
if "osGetTime()-p.since>=80" not in pred:
    errors.append("prediction debounce not 80 ms")

whole = "\n".join((root / p).read_text(errors="replace")
                  for p in ("include/manga_parse.h", "include/manga_locale.h", "source/manga.cpp")
                  if (root / p).exists())
for marker in ("mangapill.com", "mangakatana.com", "leercapitulo.co",
               "inmanga", "remanga", "mangalib", "MangaPill", "MangaKatana",
               "LeerCapitulo", "InManga", "ReManga", "MangaLib"):
    if marker.lower() not in whole.lower():
        errors.append(f"provider marker missing: {marker}")

all_src = "\n".join(sources.values())
if "CURLOPT_SSL_VERIFYPEER,0L" in all_src or "CURLOPT_SSL_VERIFYHOST,0L" in all_src:
    errors.append("TLS verification disabled")

if errors:
    for e in errors:
        print("FAIL:", e)
    sys.exit(1)
print("PASS R08F2C source contracts (cancel flag, telemetry reset, disk index skip, TLS)")
