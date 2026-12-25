#!/usr/bin/env bash
# Stage a versioned CIA, optionally the HBL executable. Never installs the CIA
# on the console, never removes previous CIAs or save/download directories.
set -euo pipefail
cd "$(dirname "$0")"
SD=${1:-}; mode=${2:-}
[[ -n "$SD" && -d "$SD" ]] && mountpoint -q "$SD" || { echo "Uso: $0 /ruta/microSD [--hbl]"; exit 1; }
[[ -z "$mode" || "$mode" == --hbl ]] || { echo "Opción desconocida"; exit 1; }
sha256sum -c SHA256SUMS
cia=Manga3DS.cia; hbl=Manga3DS.3dsx
if [[ -f Manga3DS-0.2.0.cia ]]; then
 cia=Manga3DS-0.2.0.cia; hbl=Manga3DS-0.2.0.3dsx
fi
[[ -f "$cia" && $(head -c4 "$hbl") == 3DSX ]]
# Refuse any payload that was not explicitly covered by the manifest.
for selected in "$cia" "$hbl"; do
  awk -v target="$selected" '$2==target { n++ } END { exit n!=1 }' SHA256SUMS || { echo "Binario no verificado: $selected" >&2; exit 1; }
done
backup=$(mktemp -d "$HOME/Manga3DS-0.2.0-respaldo-XXXXXXXX")
# Save independent metadata for both possible layouts. No mutation to source.
for rel in 3ds/manga3ds config/manga3ds; do
 if [[ -d "$SD/$rel" ]]; then
  mkdir -p "$backup/$rel"
  find "$SD/$rel" -maxdepth 1 -type f -exec cp -p -- {} "$backup/$rel/" \;
 fi
done
# Make a new versioned CIA file; previous CIAs and installed title are untouched.
stage(){
 local src=$1 dest=$2;local temp
 mkdir -p "$(dirname "$dest")"
 if [[ -f "$dest" ]]; then cp -p -- "$dest" "$backup/$(basename "$dest").previous"; fi
 temp=$(mktemp "$(dirname "$dest")/.r12-stage-XXXXXXXX")
 if ! cp -- "$src" "$temp" || ! cmp -s -- "$src" "$temp"; then rm -f -- "$temp"; return 1; fi
 sync
 mv -f -- "$temp" "$dest"
 sync
 cmp -s -- "$src" "$dest"
 sha256sum -- "$dest"
}
stage "$cia" "$SD/cias/Manga3DS-0.2.0.cia"
if [[ "$mode" == --hbl ]]; then
 stage "$hbl" "$SD/3ds/manga3ds/Manga3DS.3dsx"
fi
echo "Respaldo de metadatos/ejecutables anteriores: $backup"
echo "CIA copiada. En FBI selecciona sólo Manga3DS-0.2.0.cia."
