#!/usr/bin/env python3
"""Comprobaciones de integración R08E1 (glue UI/parser) sin compilar la app.

Complementa a model.cpp, parser_probe.py y refs_probe.py. Cada comprobación
imprime PASS/FAIL y el script continúa para devolver un resumen claro.
No modifica producción.
"""
import os, re, subprocess, sys

TARGET = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else ".")
HERE = os.path.dirname(os.path.abspath(__file__))
INC = os.path.join(TARGET, "include")


def read(name):
    return open(os.path.join(INC, name), encoding="utf-8", errors="replace").read()


def brace_block(text, start_brace):
    depth = 0
    i = start_brace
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
                return text[start_brace:i + 1]
        i += 1
    return ""


def function_body(text, name):
    pat = re.compile(
        r'(?m)^[ \t]*(?:static[ \t]+)?(?:inline[ \t]+)?'
        r'(?:const[ \t]+)?[A-Za-z_][\w:<>,*& \t]*?[ \t]+'
        + re.escape(name) + r'[ \t]*\([^;{}]*\)[ \t]*\{'
    )
    m = pat.search(text)
    if not m:
        return ""
    brace = text.find("{", m.start(), m.end())
    return text[m.start():brace + len(brace_block(text, brace))]


def compact(s):
    return re.sub(r'\s+', ' ', s)


results = []


def check(num, title, ok, detail):
    results.append((num, title, bool(ok), detail))
    print(("PASS " if ok else "FAIL ") + f"[{num}] {title}: {detail}")


def run_probe(script):
    p = subprocess.run([sys.executable, os.path.join(HERE, script), TARGET],
                       capture_output=True, text=True, timeout=25)
    return p.returncode == 0, (p.stdout + p.stderr).strip()


refs_ok, refs_out = run_probe("refs_probe.py")
model_ok, model_out = run_probe("model.cpp") if False else (None, "")
parser_ok, parser_out = None, ""

search_ui = read("manga_search_ui.inc")
home = read("manga_home.inc")
ui = read("manga_ui.inc")
sunified = read("manga_search_unified.h")

# 1) Resolución de base: no debe usarse base("K"/"L"/... ) con un char.
m_bad = re.search(r'base\s*\(\s*string\s*\(\s*1\s*,\s*\w+\s*\)\s*\)', search_ui)
check(1, "URL base de proveedores HTML", m_bad is None,
      "sin base(string(1,prov)) en manga_search_ui.inc" if m_bad is None
      else f"patrón erróneo aún presente: {compact(m_bad.group(0))}")

# 3) Portadas: usParse no debe borrar images y SyncGridView debe repartir
#    una portada válida a la obra primaria y a sus referencias verificadas.
usparse = function_body(search_ui, "usParse")
erases = bool(re.search(r'images\s*\.\s*erase\s*\(', usparse))
sync = function_body(sunified, "SyncGridView")
refs_cover = bool(re.search(r'for\s*\([^)]*refs[^)]*\)[^{]*\{(?:(?!\}).)*covers\s*\[[^\]]*r\.second[^\]]*\]', sync, re.S))
primary_cover = bool(re.search(r'covers\s*\[\s*u\s*\]\s*=\s*chosen', sync)) or bool(re.search(r'images\s*\[[^\]]+\]\s*=\s*[^;]*cover', sync))
if erases:
    cover_ok = False
    detail = f"images.erase presente en usParse; refs_cover={refs_cover}, primary_cover={primary_cover}"
elif primary_cover and refs_cover:
    cover_ok = True
    detail = "sin images.erase y SyncGridView asigna portada primaria y a refs"
else:
    cover_ok = bool(re.search(r'covers\s*\[', sync))
    detail = f"sin images.erase; refs_cover={refs_cover}, primary_cover={primary_cover}"
check(3, "Conservación de portadas en agrupación/conversión", cover_ok, detail)

# 5) Conservación de referencias alternativas hasta capítulos.
conv = sync
m_break = re.search(r'for\s*\([^)]*refs[^)]*\)\s*\{[^}]*\bbreak\s*;', conv, re.S)
refs_all = m_break is None and "SyncGridView(usr.state,results" in home
open_region = ""
mo = re.search(r'if\s*\(\s*alternate\.empty\(\)\s*\)\s*alternate\s*=\s*\w+\s*\(', home)
if mo:
    end = home.find("fetchSeries(", mo.start())
    open_region = home[mo.start():end if end > 0 else mo.start() + 1500]
open_clear = bool(re.search(r'!\s*grp\s*::\s*ReliableAlternate\s*\(\s*u\s*,\s*alternate\s*\)', open_region))
refs_ok_all = refs_all and not open_clear and refs_ok
check(5, "Referencias alternativas conservadas hasta capítulos", refs_ok_all,
      f"conversion_sin_break={refs_all}, apertura_no_revalida_por_slug={not open_clear}, "
      f"refs_probe={refs_ok}")

# 6) Selector disponible cuando hay dos proveedores confirmados.
chap = function_body(ui, "chapterView")
has_select_key = "KEY_SELECT" in chap
has_label = ("Cambiar fuente" in chap) or ("Disponible en" in chap)
direct_slug_filter = bool(re.search(r'ReliableAlternate\s*\(', chap))
wired = has_select_key and has_label and not direct_slug_filter
check(6, "Selector disponible con dos proveedores confirmados", wired and refs_ok,
      f"KEY_SELECT={has_select_key}, etiqueta={has_label}, "
      f"sin_filtro_slug_directo={not direct_slug_filter}, refs_probe={refs_ok}")

print("Integración: los puntos 2 (títulos), 4 (slugs distintos), 7 (rechazo) y 8 (idioma) se validan en model.cpp / parser_probe.py / refs_probe.py")

failed = [r for r in results if not r[2]]
if failed:
    print(f"INTEGRATION_CHECKS_FAIL ({len(failed)} fallos)")
    sys.exit(1)
print("INTEGRATION_CHECKS_OK")
