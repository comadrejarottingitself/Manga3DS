#!/usr/bin/env python3
"""R08F2B static source/contract checks (no runtime, no network)."""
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
for needle in (build, 'BUILD_NAME', 'RELEASE_NOTES_SHORT'):
    if not needle or needle not in ver:
        errors.append(f"version.h missing {needle}")
if not build or build not in mk:
    errors.append("Makefile DEFAULT_APP_DESCRIPTION does not match version.h")

sources = {p: read(p) for p in [
    "source/manga.cpp", "source/shared/manga_online.cpp",
    "include/manga_ui.inc", "include/manga_search_ui.inc",
    "include/manga_prediction.inc",
]}
for name, text in sources.items():
    if "0.2.0-R08F2-ANTIGRAVITY-EXP" in text:
        errors.append(f"{name} still contains old R08F2 version string")

# Telemetry: delta summary and session-end summary, timestamped lines.
metrics = read("include/manga_net_metrics.h")
for needle in ("ReadDelta", "failures", "bool ok = true", "deltaLock"):
    if needle not in metrics:
        errors.append(f"manga_net_metrics.h missing {needle}")
audit = read("include/manga_audit19.h")
for needle in ("scope=session_end", "appendTimestamp", "t_ms="):
    if needle not in audit:
        errors.append(f"manga_audit19.h missing {needle}")
online = sources["source/shared/manga_online.cpp"]
for needle in ("scope=since_prev", "ReadDelta"):
    if needle not in online:
        errors.append(f"manga_online.cpp missing {needle}")

# InManga POST fix: POSTFIELDS must point to a persistent field (ch.postBody).
search = sources["include/manga_search_ui.inc"]
if "CURLOPT_POSTFIELDS,ch.postBody.c_str()" not in search:
    errors.append("InManga POST body not stored in ch.postBody")
if re.search(r"CURLOPT_POSTFIELDS\s*,\s*post\.c_str\(\)", search):
    errors.append("InManga dangling local post.c_str() still present")

# R08F2B page index skip (hot-path microSD cost) and earlier prediction.
manga = sources["source/manga.cpp"]
if "pageIndexPersisted05" not in manga or 'eventf("index_save"' not in manga:
    errors.append("manga.cpp missing page index persistence skip/instrumentation")
pred = sources["include/manga_prediction.inc"]
if "osGetTime()-p.since>=80" not in pred:
    errors.append("manga_prediction.inc debounce not reduced to 80 ms")

# Six providers base URLs referenced from source tree.
whole = "\n".join((root / p).read_text(errors="replace")
                  for p in ["include/manga_parse.h", "include/manga_locale.h", "source/manga.cpp"]
                  if (root / p).exists())
for marker in ("mangapill.com", "mangakatana.com", "leercapitulo.co",
               "inmanga", "remanga", "mangalib", "MangaPill", "MangaKatana",
               "LeerCapitulo", "InManga", "ReManga", "MangaLib"):
    if marker.lower() not in whole.lower():
        errors.append(f"provider marker missing: {marker}")

# TLS validation invariants are not weakened in the touched files.
all_src = "\n".join(sources.values()) + online
if "CURLOPT_SSL_VERIFYPEER,0L" in all_src or "CURLOPT_SSL_VERIFYHOST,0L" in all_src:
    errors.append("TLS verification disabled")

if errors:
    for e in errors:
        print("FAIL:", e)
    sys.exit(1)
print("PASS R08F2B source contracts (version, telemetry, InManga POST, index_save, six providers, TLS)")
