#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
mkdir -p "$d/pkg" "$d/sd/3ds/manga3ds" "$d/sd/config/manga3ds" "$d/sd/cias" "$d/home" "$d/bin"
cp instalar-r12-rebuild-nocturne.sh "$d/pkg/"
printf 'real-ish cia fixture' > "$d/pkg/Manga3DS.cia"
printf '3DSXfake package' > "$d/pkg/Manga3DS.3dsx"
(cd "$d/pkg"; sha256sum Manga3DS.cia Manga3DS.3dsx > SHA256SUMS)
printf 'old R11C' > "$d/sd/cias/Manga3DS-R11C.cia"
printf 'old HBL' > "$d/sd/3ds/manga3ds/Manga3DS.3dsx"
printf 'history' > "$d/sd/3ds/manga3ds/history"
printf 'progress' > "$d/sd/config/manga3ds/progressV2"
printf '#!/bin/sh\nexit 0\n' > "$d/bin/mountpoint";chmod +x "$d/bin/mountpoint"
export HOME="$d/home" PATH="$d/bin:$PATH"
"$d/pkg/instalar-r12-rebuild-nocturne.sh" "$d/sd" >/dev/null
cmp "$d/pkg/Manga3DS.cia" "$d/sd/cias/Manga3DS-0.2.0-R12-REBUILD-NOCTURNE.cia"
[[ $(cat "$d/sd/3ds/manga3ds/Manga3DS.3dsx") == 'old HBL' ]]
[[ $(cat "$d/sd/cias/Manga3DS-R11C.cia") == 'old R11C' ]]
"$d/pkg/instalar-r12-rebuild-nocturne.sh" "$d/sd" --hbl >/dev/null
cmp "$d/pkg/Manga3DS.3dsx" "$d/sd/3ds/manga3ds/Manga3DS.3dsx"
[[ $(cat "$d/sd/3ds/manga3ds/history") == 'history' ]]
[[ $(cat "$d/sd/config/manga3ds/progressV2") == 'progress' ]]
find "$d/home" -name Manga3DS.3dsx.previous | grep -q .
printf 'corrupt' >> "$d/pkg/Manga3DS.cia"
if "$d/pkg/instalar-r12-rebuild-nocturne.sh" "$d/sd" >/dev/null 2>&1; then exit 1; fi
echo 'R12 staging helper: PASS (hashes, prior CIA, HBL opt-in, metadata intact, reject corrupt package)'
