#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
mkdir -p "$d/pkg" "$d/sd/3ds/manga3ds" "$d/sd/config/manga3ds" "$d/sd/cias" "$d/home" "$d/bin"
cp instalar-025.sh "$d/pkg/"
printf 'real-ish cia fixture' > "$d/pkg/Manga3DS-0.2.5.cia"
printf '3DSXfake package' > "$d/pkg/Manga3DS-0.2.5.3dsx"
(cd "$d/pkg"; sha256sum Manga3DS-0.2.5.cia Manga3DS-0.2.5.3dsx > SHA256SUMS)
printf 'old R11C' > "$d/sd/cias/Manga3DS-R11C.cia"
printf 'old HBL' > "$d/sd/3ds/manga3ds/Manga3DS.3dsx"
printf 'history' > "$d/sd/3ds/manga3ds/history"
printf 'progress' > "$d/sd/config/manga3ds/progressV2"
printf '#!/bin/sh\nexit 0\n' > "$d/bin/mountpoint";chmod +x "$d/bin/mountpoint"
export HOME="$d/home" PATH="$d/bin:$PATH"
"$d/pkg/instalar-025.sh" "$d/sd" >/dev/null
cmp "$d/pkg/Manga3DS-0.2.5.cia" "$d/sd/cias/Manga3DS-0.2.5.cia"
[[ $(cat "$d/sd/3ds/manga3ds/Manga3DS.3dsx") == 'old HBL' ]]
[[ $(cat "$d/sd/cias/Manga3DS-R11C.cia") == 'old R11C' ]]
"$d/pkg/instalar-025.sh" "$d/sd" --hbl >/dev/null
cmp "$d/pkg/Manga3DS-0.2.5.3dsx" "$d/sd/3ds/manga3ds/Manga3DS.3dsx"
[[ $(cat "$d/sd/3ds/manga3ds/history") == 'history' ]]
[[ $(cat "$d/sd/config/manga3ds/progressV2") == 'progress' ]]
find "$d/home" -name Manga3DS.3dsx.previous | grep -q .
printf 'corrupt' >> "$d/pkg/Manga3DS-0.2.5.cia"
if "$d/pkg/instalar-025.sh" "$d/sd" >/dev/null 2>&1; then exit 1; fi
# Versioned download archive must select only exactly manifest-covered payloads.
mkdir -p "$d/versioned"
cp instalar-025.sh "$d/versioned/"
V=0.2.5
printf 'versioned cia fixture' > "$d/versioned/Manga3DS-$V.cia"
printf '3DSXversioned package' > "$d/versioned/Manga3DS-$V.3dsx"
(cd "$d/versioned"; sha256sum Manga3DS-$V.cia Manga3DS-$V.3dsx > SHA256SUMS)
"$d/versioned/instalar-025.sh" "$d/sd" >/dev/null
cmp "$d/versioned/Manga3DS-$V.cia" "$d/sd/cias/Manga3DS-$V.cia"
(cd "$d/versioned"; printf 'unrelated' > Manga3DS.cia; printf '3DSXother' > Manga3DS.3dsx; sha256sum Manga3DS.cia Manga3DS.3dsx > SHA256SUMS)
if "$d/versioned/instalar-025.sh" "$d/sd" >/dev/null 2>&1; then exit 1; fi
cmp "$d/versioned/Manga3DS-$V.cia" "$d/sd/cias/Manga3DS-$V.cia"
echo '0.2.5 staging helper: PASS (hashes, prior CIA, HBL opt-in, metadata intact, versioned archive, reject corrupt or unmanifested package)'
