#!/usr/bin/env python3
"""R08E3 source contracts: the production adapter must keep the guarantees the
pure model already proves. This is a static gate, not a model test."""
from pathlib import Path
import sys

root = Path(__file__).resolve().parents[2]
src = (root / "source" / "manga.cpp").read_text(encoding="utf-8", errors="replace")
home = (root / "include" / "manga_home.inc").read_text(encoding="utf-8", errors="replace")
mig = (root / "include" / "manga_migration.h").read_text(encoding="utf-8", errors="replace")
prog = (root / "include" / "manga_shared_progress.h").read_text(encoding="utf-8", errors="replace")

checks = []
def need(name, cond, why):
    checks.append((name, bool(cond), why))

need("logicalWorkKey uses CanonicalKey", "prog::CanonicalKey(keys)" in src,
     "identity must be a single canonical key, not a compound string")
need("logicalWorkKey consults registered alternate",
     "registeredAlternateFor(u)" in src,
     "identity must survive when unifiedAlternates is empty")
need("lookup accepts candidate keys", "workKeyCandidates(parent)" in src,
     "pre-pairing records must stay reachable")
need("progress migration on discovery", "reconcileProgressKeys();" in home,
     "a new pair must migrate old progress keys")
need("progress save reports real result", "persisted=%d" in src,
     "logs must not claim success on failure")
need("progress save retries once", "progress_save retry" in src,
     "transient SD contention during transfers")
need("progress load has backup fallback", "progress_load origin=%s" in src and
     'progressPath()+".old"' in src,
     "progressV2.old must be used when the primary is corrupt or missing")
need("progress load preserves corrupt copy", ".corrupt" in src,
     "forensic copy of damaged progressV2")
need("unknown local age is a conflict", "conflict-unknown-age" in prog,
     "an old shared marker must not beat a local bookmark of unknown age")
need("marker carries its own stamp", "to_string(progressNow())" in src,
     "FAT32 mtime may be 0")
need("no FIFO eviction", "recs.begin() + (recs.size() - kMaxRecords)" not in prog,
     "user progress must not be evicted as a cache")
need("write is verified", "fs.read(tmp) != content" in mig,
     "partial writes must be detected")
need("backup written before primary", "writeAtomic(old, prev)" in mig,
     "the only valid backup must never be deleted first")
need("backup failure aborts save", "Cannot secure the previous version" in mig,
     "a failed backup must not proceed to replace the primary")
need("library recovery from .old", "recovered-old" in mig,
     "power cut between remove and rename must recover")
need("distinct corruptions preserved", "kLibraryFile) + \".corrupt.\"" in mig,
     "second corruption must not overwrite the first")
need("compatible ref attaches to work", "CompatibleWork(lib, url)" in mig,
     "reconciliation must not duplicate a work")
need("offline CBZ preserved", "AttachLocalDownload" in mig,
     "local downloads without URL must stay accessible")
need("atomic replace in production", "atomicReplace(file,c)" in src,
     "SdLibraryFs must use the verified atomic writer")
need("no destructive alts.clear in grouping",
     "alts.clear();" not in home,
     "verified pairs must survive another search")

failed = [c for c in checks if not c[1]]
for name, ok, why in checks:
    print(("PASS " if ok else "FAIL ") + name + (" - " + why if not ok else ""))
if failed:
    print("SOURCE_CONTRACTS_FAIL (%d)" % len(failed))
    sys.exit(1)
print("PASS R08E3 source contracts (%d)" % len(checks))
