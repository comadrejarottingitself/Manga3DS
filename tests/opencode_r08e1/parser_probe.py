#!/usr/bin/env python3
"""Sonda de integración sobre el parser real usParse() de R08E1.

Extrae por nombre (con cierre de llaves) usParse() y sus dependencias desde
include/manga_search_ui.inc / include/manga_ui.inc, y las compila en un
arnés host mínimo junto con los fixtures HTML/JSON. No modifica producción
ni compila la aplicación completa.
"""
import os, re, subprocess, sys, tempfile

TARGET = os.path.abspath(sys.argv[1])
HERE = os.path.dirname(os.path.abspath(__file__))
FIX = os.path.join(HERE, "fixtures")
INC = os.path.join(TARGET, "include")


def matching_brace(text, open_idx):
    depth = 0
    i = open_idx
    n = len(text)
    quote = None
    while i < n:
        c = text[i]
        if quote:
            if c == '\\':
                i += 2
                continue
            if c == quote:
                quote = None
            i += 1
            continue
        if text.startswith("//", i):
            j = text.find("\n", i)
            i = n if j < 0 else j + 1
            continue
        if text.startswith("/*", i):
            j = text.find("*/", i + 2)
            i = n if j < 0 else j + 2
            continue
        if c in ('"', "'"):
            quote = c
        elif c == '{':
            depth += 1
        elif c == '}':
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    raise RuntimeError("llave sin cerrar")


DEF_RE = re.compile(
    r'(?m)^(?:static[ \t]+)?(?:inline[ \t]+)?'
    r'(?:const[ \t]+)?[A-Za-z_][\w:<>,*& \t]*?[ \t]+(\w+)[ \t]*'
    r'\([^;{}]*\)[ \t]*\{'
)


def collect_defs(path):
    text = open(path, encoding="utf-8", errors="replace").read()
    defs = {}
    for m in DEF_RE.finditer(text):
        name = m.group(1)
        if name in ("if", "for", "while", "switch", "catch"):
            continue
        start = m.start()
        brace = text.find("{", m.start(), m.end())
        try:
            end = matching_brace(text, brace)
        except Exception:
            continue
        if name not in defs or end - start > len(defs[name]):
            defs[name] = text[start:end]
    return defs


search_ui = os.path.join(INC, "manga_search_ui.inc")
ui_inc = os.path.join(INC, "manga_ui.inc")
defs = {}
defs.update(collect_defs(ui_inc))
defs.update(collect_defs(search_ui))

if "usParse" not in defs:
    print("FAIL: no se encontró usParse() en manga_search_ui.inc (¿refactor sin adaptar la sonda?)")
    sys.exit(1)

# Cierre transitivo de dependencias definidas en los .inc.
needed = set()
queue = ["usParse", "discover"]
while queue:
    name = queue.pop()
    if name in needed or name not in defs:
        continue
    needed.add(name)
    body = defs[name]
    for ident in re.findall(r'\b([A-Za-z_]\w*)\s*\(', body):
        if ident in defs and ident not in needed:
            queue.append(ident)

# No extraer funciones que dependan de curl/red/UI por error de nombre.
for forbidden in ("usStartChannel", "usCloseChannel", "runUnifiedSearchFlow", "usDraw",
                  "usProgress", "usReceive", "artFor", "box", "cacheRead", "cover",
                  "label12", "makeRoomForArt", "metric", "owner", "readProgress",
                  "thumb", "trimArt", "extractCoverUrl", "titleOf"):
    needed.discard(forbidden)

snippets = "\n\n".join(defs[n] for n in defs if n in needed)

harness = r'''
#include "manga_parse.h"
#include "manga_remanga.h"
#include "manga_mangalib.h"
#include "manga_unified.h"
#include "manga_grouping.h"
#include "manga_chapters.h"
#include "manga_search_unified.h"
#include "manga_locale.h"
#include "manga_policy.h"
#include <cassert>
#include <cctype>
#include <cstring>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
using namespace std;
using namespace m3;
using namespace m3::suni;

map<string, string> images;

''' + snippets + r'''

static string slurp(const string &p) {
  ifstream f(p, ios::binary);
  assert(f.good());
  return string((istreambuf_iterator<char>(f)), istreambuf_iterator<char>());
}
static string lower(string s) {
  for (char &c : s) c = (char)tolower((unsigned char)c);
  return s;
}
static int failures = 0;
static void fail(const string &msg) { cerr << "FAIL " << msg << "\n"; failures++; }
static string coverOf(const suni::Item &it) {
  if (!it.cover.empty()) return it.cover;
  auto p = images.find(it.url);
  return p == images.end() ? string() : p->second;
}
static void checkHtml(char prov, const string &file, const string &base,
                      const string &titleNeedle, bool rejectPBase) {
  string body = slurp(file);
  vector<suni::Item> out;
  images.clear();
  bool ok = usParse(prov, body, "", out);
  if (!ok || out.empty()) {
    fail(string("html provider=") + prov + " file=" + file +
         " ok=" + to_string(ok) + " items=" + to_string(out.size()) +
         " (URL base mal resuelta o sin enlaces)");
    return;
  }
  bool goodUrl = false, goodTitle = false, goodCover = false, badPUrl = false;
  for (const auto &it : out) {
    if (starts(it.url, base)) goodUrl = true;
    if (rejectPBase && starts(it.url, P) && prov != 'P') badPUrl = true;
    string t = lower(it.title);
    bool numericOnly = !t.empty() && t.find_first_not_of("0123456789") == string::npos;
    if (t.find(titleNeedle) != string::npos && !numericOnly) goodTitle = true;
    string c = coverOf(it);
    if (starts(c, "https://")) {
      if (prov == 'L' && !starts(c, L)) {
        fail(string("cover L resuelta con otra base: ") + c);
      } else {
        goodCover = true;
      }
    }
  }
  if (badPUrl) fail(string("html provider=") + prov + " usa base MangaPill: " + out[0].url);
  if (!goodUrl) {
    string u = out[0].url;
    fail(string("html provider=") + prov + " sin URL bajo " + base + " (url='" + u + "')");
  }
  if (!goodTitle)
    fail(string("html provider=") + prov + " titulo no real (id/slug): '" + out[0].title + "'");
  if (!goodCover)
    fail(string("html provider=") + prov + " sin portada valida; url='" + out[0].url + "' cover='" + coverOf(out[0]) + "'");
  if (goodUrl && goodTitle && goodCover && !badPUrl)
    cout << "PASS html provider=" << prov << " items=" << out.size()
         << " title='" << out[0].title << "' cover='" << coverOf(out[0]) << "'\n";
}

int main(int argc, char **argv) {
  string fx = argv[1];
  checkHtml('P', fx + "/p_search.html", P, "berserk", false);
  checkHtml('K', fx + "/k_search.html", K, "berserk", true);
  checkHtml('L', fx + "/l_search.html", L, "berserk", true);
  checkHtml('I', fx + "/i_search.html", I, "berserk", true);

  // R: tarjeta JSON con título real (main_name) y portada.
  {
    const string js = R"JSON({"results":[{"dir":"berserk-slug","main_name":"Berserk Real","cover":{"mid":"/media/berserk.jpg"}}]})JSON";
    vector<suni::Item> out;
    bool ok = usParse('R', js, "", out);
    if (!ok || out.empty() || out[0].title != "Berserk Real" ||
        out[0].cover.find("/media/berserk.jpg") == string::npos) {
      fail(string("json provider=R title/cover: ok=") + (ok ? "1" : "0") +
           (out.empty() ? " empty" : " title='" + out[0].title + "' cover='" + out[0].cover + "'"));
    } else {
      cout << "PASS json provider=R title='" << out[0].title << "'\n";
    }
  }
  // M: tarjeta JSON con título real (rus_name) y portada.
  {
    const string js = R"JSON({"data":[{"slug":"kuro-slug","rus_name":"Kuro Real","cover":{"default":"https://cover.cdnlibs.org/uploads/cover/kuro.jpg"}}]})JSON";
    vector<suni::Item> out;
    bool ok = usParse('M', js, "", out);
    if (!ok || out.empty() || out[0].title != "Kuro Real" || out[0].cover.empty()) {
      fail(string("json provider=M title/cover: ok=") + (ok ? "1" : "0") +
           (out.empty() ? " empty" : " title='" + out[0].title + "' cover='" + out[0].cover + "'"));
    } else {
      cout << "PASS json provider=M title='" << out[0].title << "'\n";
    }
  }
  // Pair integration: real usParse output fed into the unified search model.
  {
    auto parseOne = [&](char p, const string &body, vector<suni::Item> &v) {
      images.clear();
      return usParse(p, body, "", v);
    };
    auto pairCheck = [&](Lang lang, char pa, const string &ba, char pb, const string &bb,
                         const string &title) -> bool {
      vector<suni::Item> a, b;
      if (!parseOne(pa, ba, a) || !parseOne(pb, bb, b) || a.empty() || b.empty()) return false;
      UnifiedSearch s;
      unsigned long long t = 1000;
      s.Begin(lang, title, t);
      Update ua; ua.kind = Update::Results; ua.provider = pa; ua.generation = s.Generation(); ua.items = a;
      vector<Change> ch; s.Apply(ua, ++t, &ch);
      Update ub; ub.kind = Update::Results; ub.provider = pb; ub.generation = s.Generation(); ub.items = b;
      s.Apply(ub, ++t, &ch);
      if (s.Entries().empty()) return false;
      const Entry &e = s.Entries()[0];
      if (e.refs.size() != 2) return false;
      vector<string> results; map<string, string> alts, covers, fallback; int sel = 0;
      SyncGridView(s, results, alts, covers, fallback, sel, e.id);
      char qa = 0, qb = 0;
      for (const auto &r : e.refs) { if (qa == 0) qa = r.first; else qb = r.first; }
      if (!((qa == pa && qb == pb) || (qa == pb && qb == pa))) return false;
      for (const auto &r : e.refs)
        if (covers[r.second].empty() || !starts(covers[r.second], "https://")) return false;
      cout << "PASS pair provider=" << pa << "+" << pb << " lang=" << locale::Code(lang)
           << " title='" << e.title << "' refs=" << e.refs.size() << "\n";
      return true;
    };
    const string pB = slurp(fx + "/p_search.html"), kB = slurp(fx + "/k_search.html");
    const string lB = slurp(fx + "/l_search.html"), iB = slurp(fx + "/i_search.html");
    const string rB = R"JSON({"results":[{"dir":"berserk-slug","main_name":"Berserk Real","cover":{"mid":"/media/berserk.jpg"}}]})JSON";
    const string mB = R"JSON({"data":[{"slug":"berserk-slug","rus_name":"Berserk Real","cover":{"default":"https://cover.cdnlibs.org/uploads/cover/kuro.jpg"}}]})JSON";
    if (!pairCheck(Lang::En, 'P', pB, 'K', kB, "berserk")) fail("pair P+K no agrupa");
    if (!pairCheck(Lang::En, 'K', kB, 'P', pB, "berserk")) fail("pair K+P no agrupa");
    if (!pairCheck(Lang::Es, 'L', lB, 'I', iB, "berserk")) fail("pair L+I no agrupa");
    if (!pairCheck(Lang::Es, 'I', iB, 'L', lB, "berserk")) fail("pair I+L no agrupa");
    if (!pairCheck(Lang::Ru, 'R', rB, 'M', mB, "Berserk Real")) fail("pair R+M no agrupa");
    if (!pairCheck(Lang::Ru, 'M', mB, 'R', rB, "Berserk Real")) fail("pair M+R no agrupa");
  }
  if (failures) {
    cerr << "PARSER_PROBE_FAIL (" << failures << " fallos)\n";
    return 1;
  }
  return 0;
}
'''

with tempfile.TemporaryDirectory(prefix="opencode_r08e1_") as td:
    cpp = os.path.join(td, "probe.cpp")
    exe = os.path.join(td, "probe")
    open(cpp, "w", encoding="utf-8").write(harness)
    cc = subprocess.run(["g++", "-std=c++17", "-O0", "-I", INC, cpp, "-o", exe],
                        capture_output=True, text=True)
    if cc.returncode != 0:
        print("FAIL: no se pudo compilar la sonda de parser contra R08E1")
        print(cc.stderr[:4000])
        sys.exit(1)
    run = subprocess.run([exe, FIX], capture_output=True, text=True)
    sys.stdout.write(run.stdout)
    if run.returncode != 0:
        sys.stderr.write(run.stderr)
        sys.exit(run.returncode)
if run.returncode == 0:
    print("PARSER_PROBE_OK")
