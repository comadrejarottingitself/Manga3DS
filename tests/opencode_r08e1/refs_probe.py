#!/usr/bin/env python3
"""Sonda de integración de referencias alternativas (R08E1 / OpenCode).

Extrae la función real reliableAlternateFor() de include/manga_home.inc y la
compila en un arnés host con mapas/unifiedAlternates controlados. Verifica que
una pareja confirmada por agrupación por título (slugs distintos) sobrevive
hasta el consumidor que chapterView() usa para habilitar SELECT.

No modifica producción ni compila la aplicación completa.
"""
import os, re, subprocess, sys, tempfile

TARGET = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else ".")
INC = os.path.join(TARGET, "include")


def matching_brace(text, open_idx):
    depth = 0
    i = open_idx
    quote = None
    n = len(text)
    while i < n:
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
            i = n if j < 0 else j + 1
            continue
        if text.startswith("/*", i):
            j = text.find("*/", i + 2)
            i = n if j < 0 else j + 2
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
    raise RuntimeError("llave sin cerrar")


home = open(os.path.join(INC, "manga_home.inc"), encoding="utf-8", errors="replace").read()
m = re.search(
    r'(?m)^[ \t]*(?:static[ \t]+)?(?:inline[ \t]+)?'
    r'(?:const[ \t]+)?[A-Za-z_][\w:<>,*& \t]*?[ \t]+reliableAlternateFor[ \t]*\([^;{}]*\)[ \t]*\{',
    home)
if not m:
    print("FAIL: no se encontró reliableAlternateFor() en manga_home.inc "
          "(¿refactor? adaptar el extractor de refs_probe.py)")
    sys.exit(1)
brace = home.find("{", m.start(), m.end())
func = home[m.start():matching_brace(home, brace)]
mp = re.search(
    r'(?m)^[ \t]*(?:static[ \t]+)?(?:inline[ \t]+)?'
    r'(?:const[ \t]+)?bool[ \t]+isReliablePair[ \t]*\([^;{}]*\)[ \t]*\{',
    home)
if not mp:
    print("FAIL: no se encontró isReliablePair() en manga_home.inc")
    sys.exit(1)
brace = home.find("{", mp.start(), mp.end())
pair_func = home[mp.start():matching_brace(home, brace)]

# Tipo de unifiedAlternates: admitir string o lista por primaria.
decl = re.search(r'(?m)^[ \t]*map[ \t]*<[ \t]*string[ \t]*,[ \t]*([^>]+?)[ \t]*>[ \t]*unifiedAlternates[ \t]*;', home)
alt_type = (decl.group(1) if decl else "string").strip()
is_list = ("vector" in alt_type or "List" in alt_type)
set_code = ""
if is_list:
    set_code = "unifiedAlternates[a].push_back(b);"
else:
    set_code = "unifiedAlternates[a]=b;"

harness = r'''
#include "manga_parse.h"
#include "manga_grouping.h"
#include "manga_locale.h"
#include "manga_policy.h"
#include "manga_unified.h"
#include "manga_search_unified.h"
#include <iostream>
#include <map>
#include <string>
#include <vector>
using namespace std;
using namespace m3;
using List = vector<string>;
List results;
map<string, string> unifiedAlternates_placeholder;
''' + (
    "map<string, vector<string>> unifiedAlternates;\n"
    if is_list else
    "map<string, string> unifiedAlternates;\n"
) + r'''
List feed, feedK, feedR, feedM;
static List load(const string&) { return {}; }
''' + pair_func + "\n" + func + r'''

static int failures = 0;
static void expectAlternate(const string &a, const string &b, bool expect,
                            const string &why) {
  unifiedAlternates.clear();
  if (expect && true) {
  }
  // Poblado según el tipo detectado en tiempo de generación.
  SETCODE
  string got = reliableAlternateFor(a);
  bool ok = expect ? (got == b) : got.empty();
  if (!ok) {
    cerr << "FAIL [" << why << "] reliableAlternateFor('" << a << "') = '"
         << got << "' (esperado " << (expect ? "'" + b + "'" : "vacío") << ")\n";
    failures++;
  } else {
    cout << "PASS [" << why << "] reliableAlternateFor devolvió '"
         << (got.empty() ? "(vacío)" : got) << "'\n";
  }
}

int main() {
  const string pu = string(P) + "/manga/12345/berserk";
  const string ku = string(K) + "/manga/berserk-manga.77";
  const string lu = string(L) + "/manga/nciqcwcvc2/berserk-glossary/";
  const string iu = string(I) + "/ver/manga/BerserkGlossary/5cc13fca-2e10-41e7-bbca-d70353d6a55a";
  const string ru = string(RSITE) + "/titles/berserk";
  const string mu = string(MSITE) + "/manga/berserk-slug";

  // Precondición del defecto: los slugs difieren; la agrupación es por título.
  if (grp::ReliableAlternate(pu, ku)) {
    cerr << "NOTA: el fixture P/K tiene SeriesKey coincidente; no prueba slugs distintos\n";
  }
  if (grp::ReliableAlternate(lu, iu)) {
    cerr << "NOTA: el fixture L/I tiene SeriesKey coincidente; no prueba slugs distintos\n";
  }
  if (string(grp::SeriesKey(lu)) == string(grp::SeriesKey(iu))) {
    cerr << "FAIL: fixture L/I sin slugs distintos\n";
    return 1;
  }

  // 5) Una pareja P<->K confirmada por título debe sobrevivir.
  expectAlternate(pu, ku, true, "P confirmado por título con K (slug distinto)");
  expectAlternate(ku, pu, true, "K confirmado por título con P (slug distinto)");
  // 4/5) Pareja ES L<->I confirmada por título, ids/esquemas distintos.
  expectAlternate(lu, iu, true, "L confirmado por título con I (slug distinto)");
  // 8) Aislamiento lingüístico: un mapa con pareja de otro idioma no debe usarse.
  expectAlternate(pu, ru, false, "rechazo P->R por idioma distinto");
  expectAlternate(lu, ku, false, "rechazo L->K por idioma distinto");
  // Rechazo mismo proveedor.
  {
    const string pu2 = string(P) + "/manga/99999/berserk";
    expectAlternate(pu, pu2, false, "rechazo P->P mismo proveedor");
  }
  if (failures) {
    cerr << "REFS_PROBE_FAIL (" << failures << " fallos)\n";
    return 1;
  }
  cout << "REFS_PROBE_OK\n";
  return 0;
}
'''.replace("SETCODE", set_code)

with tempfile.TemporaryDirectory(prefix="opencode_refs_") as td:
    cpp = os.path.join(td, "refs.cpp")
    exe = os.path.join(td, "refs")
    open(cpp, "w", encoding="utf-8").write(harness)
    # R08E3: registeredAlternateFor() lives in manga.cpp (libraryV2 adapter);
    # the extracted function is compiled without it via the documented macro.
    cc = subprocess.run(["g++", "-std=c++17", "-O0", "-DM3_NO_LIBRARY_ALTERNATES", "-I", INC, cpp, "-o", exe],
                        capture_output=True, text=True)
    if cc.returncode != 0:
        print("FAIL: no se pudo compilar la sonda de referencias contra R08E1")
        print(cc.stderr[:4000])
        sys.exit(1)
    run = subprocess.run([exe], capture_output=True, text=True)
    sys.stdout.write(run.stdout)
    if run.returncode != 0:
        sys.stderr.write(run.stderr)
        sys.exit(run.returncode)
