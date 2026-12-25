#!/usr/bin/env python3
"""R08E3 identity probe.

Extracts the real production functions workIdentityKey(), logicalWorkKey(),
workKeyCandidates() and registeredAlternateFor() from source/manga.cpp and
compiles them against the real headers. It reproduces the P0 scenarios:
late provider discovery, restart, another search, provider temporarily down
and language isolation.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

TARGET = Path(sys.argv[1] if len(sys.argv) > 1 else ".").resolve()
INC = TARGET / "include"
SRC = (TARGET / "source" / "manga.cpp").read_text(encoding="utf-8", errors="replace")


def matching_brace(text, open_idx):
    depth = 0
    i = open_idx
    quote = None
    while i < len(text):
        c = text[i]
        if quote:
            if c == "\\":
                i += 2
                continue
            if c == quote:
                quote = None
            i += 1
            continue
        if text.startswith("//", i):
            j = text.find("\n", i)
            i = len(text) if j < 0 else j + 1
            continue
        if text.startswith("/*", i):
            j = text.find("*/", i + 2)
            i = len(text) if j < 0 else j + 2
            continue
        if c in ('"', "'"):
            quote = c
        elif c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    raise RuntimeError("unbalanced braces")


def extract(name):
    matches = list(re.finditer(r"(?m)^static [A-Za-z_][\w:<>,*& ]*?" + name + r"\(", SRC))
    if not matches:
        raise SystemExit("FAIL: %s not found in source/manga.cpp" % name)
    for m in matches:
        # Skip forward declarations: find the end of the parameter list.
        j = SRC.find(")", m.end())
        k = j + 1
        while k < len(SRC) and SRC[k] in " \t\r\n":
            k += 1
        if k >= len(SRC) or SRC[k] != "{":
            continue
        return SRC[m.start():matching_brace(SRC, k)]
    raise SystemExit("FAIL: no definition of %s" % name)


funcs = "\n".join(extract(n) for n in (
    "workIdentityKey", "registeredAlternateFor", "logicalWorkKey", "workKeyCandidates"))

harness = r'''
#include "manga_parse.h"
#include "manga_grouping.h"
#include "manga_unified.h"
#include "manga_search_unified.h"
#include "manga_shared_progress.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
using namespace m3;
using namespace std;
map<string,string> unifiedAlternates;
static uid::Library libraryUnified;
''' + funcs + r'''

static uid::Ref mkRef(char p, const string &url) {
  uid::Ref r; r.provider = p; r.url = url; r.slug = uid::ProviderSlug(url); return r;
}

int main() {
  const string p = "https://mangapill.com/manga/1/berserk";
  const string k = "https://mangakatana.com/manga/berserk.55";
  const string r = "https://remanga.org/titles/berserk";
  const string other = "https://mangapill.com/manga/2/berserk-remake";

  // Work known only from provider P.
  uid::Work w; w.lang = locale::Lang::En; w.id = "W1";
  uid::AddRef(w, mkRef('P', p));
  libraryUnified.works[w.id] = w;
  const string before = logicalWorkKey(p);
  assert(before == workIdentityKey(p));
  printf("PASS unpaired identity is the single ref key\n");

  // Late discovery: the K ref joins the same work (persisted libraryV2).
  uid::AddRef(libraryUnified.works[w.id], mkRef('K', k));
  const string afterP = logicalWorkKey(p);
  const string afterK = logicalWorkKey(k);
  assert(afterP == afterK);
  assert(afterP == before || afterP < before); // canonical only moves down
  printf("PASS late discovery gives both providers one stable key\n");

  // Restart: same refs, unifiedAlternates empty: identical key.
  unifiedAlternates.clear();
  assert(logicalWorkKey(p) == afterP);
  assert(logicalWorkKey(k) == afterP);
  printf("PASS identity survives restart without unifiedAlternates\n");

  // Another search / session map replaced: identity unchanged.
  unifiedAlternates[p] = k; unifiedAlternates[k] = p;
  assert(logicalWorkKey(p) == afterP);
  unifiedAlternates.clear();
  assert(logicalWorkKey(p) == afterP);
  printf("PASS another search cannot change the key\n");

  // Provider temporarily down: refs still in libraryV2, key unchanged.
  assert(logicalWorkKey(k) == afterP);
  printf("PASS provider outage keeps the association\n");

  // Different work with a different slug keeps its own key.
  uid::Work w2; w2.lang = locale::Lang::En; w2.id = "W2";
  uid::AddRef(w2, mkRef('P', other));
  libraryUnified.works[w2.id] = w2;
  assert(logicalWorkKey(other) != afterP);
  printf("PASS homonym/remake with different slug stays separate\n");

  // Language isolation: a RU ref is never paired with an EN work.
  uid::Work wr; wr.lang = locale::Lang::Ru; wr.id = "W3";
  uid::AddRef(wr, mkRef('R', r));
  libraryUnified.works[wr.id] = wr;
  assert(logicalWorkKey(r) == workIdentityKey(r));
  assert(registeredAlternateFor(p) != r);
  printf("PASS no cross-language pairing\n");

  // Candidates cover canonical, own single key and the R08E2 compound form.
  vector<string> cands = workKeyCandidates(p);
  assert(!cands.empty());
  bool hasOwn = false, hasLegacy = false;
  for (const auto &c : cands) {
    if (c == workIdentityKey(p)) hasOwn = true;
    if (c == prog::LegacyPairKey(workIdentityKey(p), workIdentityKey(k))) hasLegacy = true;
  }
  assert(hasOwn && hasLegacy);
  printf("PASS lookup candidates include legacy compound key\n");

  printf("PASS R08E3 identity probe (real manga.cpp functions)\n");
  return 0;
}
'''

with tempfile.TemporaryDirectory() as d:
    cpp = os.path.join(d, "identity.cpp")
    Path(cpp).write_text(harness)
    exe = os.path.join(d, "identity")
    cc = subprocess.run(["g++", "-std=c++17", "-O1", "-g",
                         "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                         "-w", "-I", str(INC), cpp, "-o", exe],
                        capture_output=True, text=True)
    if cc.returncode != 0:
        print(cc.stderr[:4000])
        raise SystemExit("FAIL: probe did not compile")
    run = subprocess.run([exe], capture_output=True, text=True)
    sys.stdout.write(run.stdout)
    sys.stderr.write(run.stderr)
    raise SystemExit(run.returncode)
