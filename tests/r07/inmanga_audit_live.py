#!/usr/bin/env python3
"""Live audit of InManga endpoints with the same headers the app uses.
Read-only GET/POST checks. Prints one compact line per check."""
import json, re, subprocess, sys, time, os

UA = "Manga3DS/0.1.2-R07 (manga-cli)"
I = "https://inmanga.com"
CA = os.path.join(os.path.dirname(__file__), "..", "..", "ca.pem")

def curl(url, method="GET", body=None, referer=None, extra=(), timeout=25, cacert=True):
    cmd = ["curl", "-sS", "-A", UA, "-4", "--max-time", str(timeout),
           "-o", "-", "-w", "\n__META__\t%{http_code}\t%{content_type}\t%{size_download}\t%{num_redirects}\t%{url_effective}\t%{time_namelookup}\t%{time_connect}\t%{time_appconnect}\t%{time_total}\t%{ssl_verify_result}"]
    if cacert:
        cmd += ["--cacert", CA]
    if referer:
        cmd += ["-e", referer]
    if method == "POST":
        cmd += ["-X", "POST", "-H", "Content-Type: application/json", "--data-binary", body]
    cmd += list(extra) + [url]
    p = subprocess.run(cmd, capture_output=True)
    raw = p.stdout
    err = p.stderr.decode("utf-8", "ignore").strip()
    if b"\n__META__\t" not in raw:
        return {"curl_err": (err or "no meta"), "data": raw, "stderr": err}
    data, meta = raw.rsplit(b"\n__META__\t", 1)
    parts = meta.decode("utf-8", "ignore").split("\t")
    return {"status": int(parts[0]), "ctype": parts[1], "size": int(parts[2]),
            "redirects": int(parts[3]), "final": parts[4],
            "dns": float(parts[5]), "connect": float(parts[6]),
            "tls": float(parts[7]), "total": float(parts[8]),
            "sslverify": parts[9], "data": data, "stderr": err}

def search(q):
    body = json.dumps({"generes": [-1], "queryString": q, "skip": 0, "take": 10,
                       "sortby": 5, "broadcastStatus": 0, "onlyFavorites": False},
                      ensure_ascii=False, separators=(",", ":"))
    r = curl(I + "/manga/getMangasConsultResult", "POST", body,
             referer=I + "/manga/consult", timeout=15)
    txt = r.get("data", b"").decode("utf-8", "ignore")
    links = re.findall(r'href="(/ver/manga/[^"]+)"', txt)
    imgs = re.findall(r'https://cdn1\.intomanga\.com/[^"\']+', txt)
    empty = "favoriteMangaAlert" in txt and len(links) == 0
    return r, links, imgs, empty

print("== SEARCH ==")
queries = ["Berserk", "JoJo's Bizarre Adventure", "Fate/stay night", "Re:Zero",
           "Dr. Stone", "Spy x Family", "Hunter x Hunter", "Kaguya-sama",
           "corazon", "corazón", "niño", "Pokémon", "100%", "a+b",
           "no existe xyz 123456789", "   "]
for q in queries:
    r, links, imgs, empty = search(q)
    ok = r.get("status") == 200 and not r.get("curl_err")
    print(f"{q!r:34} status={r.get('status')} bytes={r.get('size')} links={len(links)} imgs={len(imgs)} empty={empty} curl={r.get('stderr','')[:40]}")
    for l in links[:2]:
        print("    ", l)

# Empty query behavior
r, links, imgs, empty = search("")
print(f"{'<vacio>':34} status={r.get('status')} bytes={r.get('size')} links={len(links)} imgs={len(imgs)} empty={empty}")

print("== SERIES / COVER / CHAPTERS / PAGES ==")
series = [
    ("Berserk", "/ver/manga/Berserk/5cc13fca-2e10-41e7-bbca-d70353d6a55a"),
    ("One Piece", None),
    ("Naruto", None),
]
# get URLs from searches
for name, url in list(series):
    if url is None:
        _, ls, _, _ = search(name)
        series[series.index((name, url))] = (name, ls[0] if ls else None)

def parse_chapters(raw):
    s = raw.replace('\\"', '"').replace('\\/', '/')
    rows = []
    for m in re.finditer(r'"Identification"\s*:\s*"([0-9A-Fa-f-]{16,})"', s):
        seg = s[m.start():m.start() + 1200]
        fm = re.search(r'"FriendlyChapterNumberUrl"\s*:\s*"([^"]+)"', seg)
        if fm and not any(r[0] == m.group(1) for r in rows):
            nm = re.search(r'"Number"\s*:\s*"([^"]*)"', seg)
            rows.append((m.group(1), fm.group(1), nm.group(1) if nm else ""))
    return rows

def get_pages(controls, chhtml, chid):
    mid = re.search(r"var mid\s*=\s*'([^']+)'", chhtml)
    cid = re.search(r"var cid\s*=\s*'([^']+)'", chhtml)
    cidv = (cid.group(1) if cid else chid).lower()
    midv = mid.group(1) if mid else None
    m = re.search(r'id="PageList"[^>]*>(.*?)</select>', controls, re.S)
    opts = re.findall(r'<option[^>]*value="([A-Za-z0-9-]{16,})"', m.group(1) if m else "")
    return midv, cidv, ["https://cdn1.intomanga.com/i/m/%s/c/%s/o/%s.jpg" % (midv, cidv, o) for o in opts]

all_page_urls = []
for name, url in series:
    if not url:
        print(name, "NO URL"); continue
    r = curl(I + url, referer=I + "/")
    html = r.get("data", b"").decode("utf-8", "ignore")
    cover = re.search(r'https://cdn1\.intomanga\.com/[^"\'\s<>\\]+', html)
    og = re.search(r'property="og:image"\s+content="([^"]+)"', html)
    print(f"[{name}] page status={r['status']} bytes={r['size']} cdn_cover={bool(cover)} og={og.group(1) if og else None} tls={r['tls']:.3f}s total={r['total']:.3f}s")
    if cover:
        c = curl(cover.group(0), referer=I + url)
        print(f"  cover {cover.group(0)[:90]} status={c.get('status')} type={c.get('ctype')} bytes={c.get('size')} sig={c.get('data',b'')[:4].hex()}")
    uuid = url.rsplit("/", 1)[1]
    cr = curl(I + "/chapter/getall?mangaIdentification=" + uuid, referer=I + url)
    rows = parse_chapters(cr.get("data", b"").decode("utf-8", "ignore"))
    nums = [r[1] for r in rows]
    order_ok = all(float(re.sub(r"[^0-9.]", "", a) or 0) <= float(re.sub(r"[^0-9.]", "", b) or 0) for a, b in zip(nums, nums[1:]))
    weird = [n for n in nums if not re.fullmatch(r"\d+(\.\d+)?", n)]
    dups = len(nums) - len(set(nums))
    print(f"  chapters status={cr['status']} bytes={cr['size']} n={len(rows)} first={nums[:3]} last={nums[-3:]} sorted={order_ok} dups={dups} weird={weird[:8]}")
    # pick chapters: first, a middle decimal if any, last, and one with special label
    picks = []
    for cond in (lambda n: n and n[1] in ("1", "0", "0.1"), lambda n: "." in n[1],
                 lambda n: n[1] == nums[-1] if nums else False):
        for row in rows:
            if cond(row) and row not in picks:
                picks.append(row); break
    if rows and rows[len(rows)//2] not in picks:
        picks.append(rows[len(rows)//2])
    for rid, friendly, number in picks[:4]:
        churl = I + "/ver/manga/" + url.rsplit("/", 2)[1] + "/" + friendly + "/" + rid
        ch = curl(churl, referer=I + url)
        ct = curl(I + "/chapter/chapterIndexControls?identification=" + rid, referer=churl)
        mid, cid, pages = get_pages(ct.get("data", b"").decode("utf-8", "ignore"), ch.get("data", b"").decode("utf-8", "ignore"), rid)
        print(f"  ch {number!r} friendly={friendly!r} page={ch.get('status')}/{ch.get('size')} mid={bool(mid)} cid={bool(cid)} controls={ct.get('status')}/{ct.get('size')} pages={len(pages)}")
        if pages:
            all_page_urls.append((name, number, friendly, rid, churl, pages))

print("== IMAGE SAMPLES ==")
# pick first image of each tested chapter plus last of first chapter
samples = []
for name, number, friendly, rid, churl, pages in all_page_urls:
    samples.append((name, number, "first", churl, pages[0]))
    samples.append((name, number, "last", churl, pages[-1]))
if all_page_urls:
    mid = all_page_urls[0]
    if len(mid[5]) > 5:
        samples.append((mid[0], mid[1], "mid", mid[4], mid[5][len(mid[5]) // 2]))
exts = ["jpg", "webp", "png"]
for name, number, which, ref, u in samples[:14]:
    r = curl(u, referer=ref)
    sig = r.get("data", b"")[:12].hex()
    print(f"{name} ch{number} {which:5} status={r.get('status')} type={r.get('ctype')} bytes={r.get('size')} redir={r.get('redirects')} tls={r.get('tls',0):.3f} total={r.get('total',0):.3f} sig={sig[:24]}")
    base = u.rsplit(".", 1)[0]
    for e in exts[1:]:
        q = curl(base + "." + e, referer=ref, timeout=15)
        print(f"    .{e}: status={q.get('status')} type={q.get('ctype')} bytes={q.get('size')}")

print("== FULL IMAGE SCAN (first tested chapter) ==")
if all_page_urls:
    name, number, friendly, rid, churl, pages = all_page_urls[0]
    bad = 0; total = 0; types = {}; sizes = []; dims = {}
    for i, u in enumerate(pages):
        r = curl(u, referer=churl, timeout=25)
        d = r.get("data", b"")
        if r.get("status") != 200 or not d.startswith(b"\xff\xd8"):
            bad += 1
            print(f"  BAD page {i+1}: status={r.get('status')} bytes={r.get('size')} type={r.get('ctype')} sig={d[:8].hex()}")
        total += r.get("size", 0)
        types[r.get("ctype")] = types.get(r.get("ctype"), 0) + 1
        sizes.append(r.get("size", 0))
        # parse JPEG dimensions from SOF marker
        try:
            j = 2; w = h = 0
            b = d
            while j + 9 < len(b):
                if b[j] != 0xFF: j += 1; continue
                m = b[j + 1]; l = (b[j + 2] << 8) + b[j + 3]
                if m in (0xC0, 0xC1, 0xC2):
                    h = (b[j + 5] << 8) + b[j + 6]; w = (b[j + 7] << 8) + b[j + 8]; break
                j += 2 + l
            dims[(w, h)] = dims.get((w, h), 0) + 1
        except Exception:
            pass
    print(f"  pages={len(pages)} bad={bad} total_bytes={total} min={min(sizes)} max={max(sizes)} types={types} dims={dims}")

print("== TLS / REDIRECT / HEADERS ==")
for host in [I, "https://www.inmanga.com", "https://cdn1.intomanga.com"]:
    r = curl(host + "/", timeout=20)
    print(f"{host} status={r.get('status')} final={r.get('final')} redir={r.get('redirects')} dns={r.get('dns',0):.3f} conn={r.get('connect',0):.3f} tls={r.get('tls',0):.3f} total={r.get('total',0):.3f} verify={r.get('sslverify')} err={r.get('stderr','')[:80]}")
for url in ["http://inmanga.com/", "http://cdn1.intomanga.com/", "https://inmanga.com"]:
    r = curl(url, timeout=20, extra=["--proto", "=https,http", "--max-redirs", "4"])
    print(f"redirect {url} status={r.get('status')} final={r.get('final')} redir={r.get('redirects')} err={r.get('stderr','')[:80]}")
# TLS 1.2 only (3DS compatible) and cert chain with openssl
for host in ["inmanga.com", "cdn1.intomanga.com"]:
    r = curl("https://" + host + "/", timeout=20, extra=["--tlsv1.2", "--tls-max", "1.2"])
    print(f"TLS1.2 {host} status={r.get('status')} tls={r.get('tls',0):.3f} verify={r.get('sslverify')} err={r.get('stderr','')[:80]}")
    p = subprocess.run(["openssl", "s_client", "-connect", host + ":443", "-servername", host,
                        "-CAfile", CA, "-tls1_2", "-brief"], input="", capture_output=True, text=True, timeout=20)
    out = (p.stdout + p.stderr)
    print("  openssl:", " | ".join(l.strip() for l in out.splitlines() if l.strip())[:300])

print("== OTHER PROVIDERS AFTER INMANGA CALLS ==")
# MangaKatana and MangaPill search endpoints used by the app
for url in ["https://mangakatana.com/page/1?search=Berserk&search_by=m_name",
            "https://mangapill.com/search?q=Berserk"]:
    r = curl(url, timeout=20)
    print(url.split("/")[2], "status=", r.get("status"), "bytes=", r.get("size"), "final=", r.get("final"), "err=", r.get("stderr", "")[:80])
