#!/usr/bin/env python3
"""Read-only post-publication gate for the permanent Manga3DS CIA link."""
import argparse
import hashlib
import json
import re
import urllib.parse
import urllib.request
from urllib.error import URLError
from pathlib import Path

REPO = "comadrejarottingitself/Manga3DS"
ASSET = "Manga3DS.cia"
MAX_BYTES = 64 * 1024 * 1024
ALLOWED_HOSTS = {"github.com", "release-assets.githubusercontent.com", "objects.githubusercontent.com"}

class ReleaseRedirect(urllib.request.HTTPRedirectHandler):
    def __init__(self):
        self.trace = []

    def redirect_request(self, req, fp, code, msg, headers, newurl):
        parsed = urllib.parse.urlsplit(newurl)
        if (parsed.scheme != "https" or parsed.hostname not in ALLOWED_HOSTS
                or parsed.username or parsed.password or parsed.port not in (None, 443)):
            raise ValueError("Unexpected release redirect origin")
        if len(self.trace) >= 4:
            raise ValueError("Too many release redirects")
        self.trace.append((code, parsed.hostname, len(headers.get("Location", ""))))
        return super().redirect_request(req, fp, code, msg, headers, newurl)

def verify(version, expected, asset=ASSET):
    if not re.fullmatch(r"\d+\.\d+\.\d+", version):
        raise ValueError("Invalid version")
    if not re.fullmatch(r"[a-f0-9]{64}", expected):
        raise ValueError("Invalid SHA-256")
    if not re.fullmatch(r"Manga3DS(?:-\d+\.\d+\.\d+)?\.cia", asset):
        raise ValueError("Invalid asset name")
    api = f"https://api.github.com/repos/{REPO}/releases/latest"
    with urllib.request.urlopen(api, timeout=30) as response:
        body = response.read(1024 * 1024 + 1)
    if len(body) > 1024 * 1024:
        raise ValueError("Oversized latest-release metadata")
    release = json.loads(body)
    if release.get("tag_name") not in (version, "v" + version) or release.get("draft") or release.get("prerelease"):
        raise ValueError("Latest stable release is not the expected version")
    matches = [a for a in release.get("assets", []) if a.get("name") == asset]
    if len(matches) != 1:
        raise ValueError(f"Latest release does not provide the required asset: {asset}")
    a = matches[0]
    size = a.get("size")
    if not isinstance(size, int) or not 0 < size <= MAX_BYTES:
        raise ValueError("Invalid release asset size")
    if a.get("digest") and a["digest"] != "sha256:" + expected:
        raise ValueError("GitHub metadata SHA-256 mismatch")
    trace = ReleaseRedirect()
    opener = urllib.request.build_opener(trace)
    url = f"https://github.com/{REPO}/releases/latest/download/{asset}"
    digest = hashlib.sha256()
    read = 0
    with opener.open(url, timeout=30) as response:
        if response.status != 200:
            raise ValueError("Asset download was not HTTP 200")
        while data := response.read(1024 * 1024):
            read += len(data)
            if read > size or read > MAX_BYTES:
                raise ValueError("Release asset exceeded declared size")
            digest.update(data)
    if read != size or digest.hexdigest() != expected:
        raise ValueError("Downloaded bytes do not match the approved artifact")
    for code, host, length in trace.trace:
        print(f"Redirect {code} -> {host}; Location length {length}")
    print(f"PASS latest {version}: {asset}, {read} bytes, SHA-256 {expected}")
    if any(code not in (301, 302, 303) or n >= 1024 for code, _, n in trace.trace):
        print("WARNING: redirect differs from FBI 2.6.1 HTTPc limits; test on physical hardware.")
    print("Physical FBI installation remains a separate validation.")
    return True

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--version", required=True)
    p.add_argument("--sha256", required=True)
    p.add_argument("--asset", default=ASSET, help="Defaults to the permanent CIA asset")
    args = p.parse_args()
    try:
        verify(args.version, args.sha256.lower(), args.asset)
    except (ValueError, OSError, URLError) as exc:
        p.exit(2, f"FAIL: {exc}\n")
