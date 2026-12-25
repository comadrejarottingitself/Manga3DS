#!/usr/bin/env bash
# Instalador R11C-DOWNLOAD-FINAL.
# Uso: bash instalar-r11c.sh /ruta/a/microSD
#
# Conserva las mejoras del instalador R11:
#   - Si Manga3DS.cia existe, SE COPIA POR DEFECTO a /cias/ (omite solo si
#     OMITIR_CIA=1). Nunca se omite silenciosamente.
#   - Verifica existencia, tamano > 0 y SHA256 EXACTO en destino tras sync.
#   - Mueve cualquier CIA anterior de Manga3DS en /cias/ a la carpeta de
#     respaldo (nunca la borra) para evitar instalar una version vieja por error.
#   - Imprime la ruta exacta y el SHA256 de cada archivo instalado.
#   - Nunca informa de exito si alguna copia o verificacion falla.
# Preserva Title ID 000400000F4A7300 y todos los datos persistentes (los respalda).
set -euo pipefail
cd "$(dirname "$0")"

SD="${1:-}"
if [[ -z "$SD" ]]; then
  echo "ERROR: falta la ruta de la microSD. Uso: $0 /ruta/montaje/microSD" >&2
  exit 1
fi
if [[ ! -d "$SD" ]]; then
  echo "ERROR: no existe la ruta $SD" >&2
  exit 1
fi
if command -v mountpoint >/dev/null 2>&1 && ! mountpoint -q "$SD"; then
  echo "ERROR: $SD no es un punto de montaje valido" >&2
  exit 1
fi

test -f R11C.sha256 || { echo "ERROR: falta R11C.sha256" >&2; exit 1; }
sha256sum -c R11C.sha256
test -s Manga3DS.elf || { echo "ERROR: falta Manga3DS.elf" >&2; exit 1; }
test -s Manga3DS.3dsx || { echo "ERROR: falta Manga3DS.3dsx" >&2; exit 1; }
grep -qF '0.2.0-R11C-DOWNLOAD-FINAL' Manga3DS.elf || {
  echo "ERROR: Manga3DS.elf no corresponde a 0.2.0-R11C-DOWNLOAD-FINAL" >&2
  exit 1
}

base="$SD/3ds/manga3ds"
if [[ ! -d "$base" ]]; then
  echo "ERROR: no existe $base en la microSD" >&2
  exit 1
fi

stamp=$(date +%Y%m%d-%H%M%S)
backup="$SD/3ds/manga3ds-respaldo-$stamp"
mkdir -p "$backup"

# Respalda los datos persistentes existentes (nunca los borra ni los reinicia).
for f in progressV2 progressV2.old libraryV2 libraryV2.old altPairs altPairs.old downqueue downqueue.old; do
  if [[ -f "$base/$f" ]]; then
    cp -p "$base/$f" "$backup/"
  fi
done
echo "Respaldo de datos persistentes en: $backup"

copy_and_verify() {
  local src="$1"
  local dst="$2"
  local label="$3"
  local tmp="${dst}.tmp"
  local src_hash tmp_hash dst_hash src_size dst_size

  if [[ ! -s "$src" ]]; then
    echo "ERROR: origen vacio o inexistente ($label): $src" >&2
    exit 1
  fi
  src_hash=$(sha256sum "$src" | awk '{print $1}')
  src_size=$(stat -c%s "$src")

  rm -f "$tmp"
  cp -f "$src" "$tmp"
  sync
  if [[ ! -s "$tmp" ]]; then
    echo "ERROR: fallo al copiar temporal ($label): $tmp" >&2
    exit 1
  fi
  tmp_hash=$(sha256sum "$tmp" | awk '{print $1}')
  if [[ "$tmp_hash" != "$src_hash" ]]; then
    echo "ERROR: SHA256 no coincide en temporal ($label): $tmp_hash != $src_hash" >&2
    rm -f "$tmp"
    exit 1
  fi

  mv -f "$tmp" "$dst"
  sync

  if [[ ! -f "$dst" || ! -s "$dst" ]]; then
    echo "ERROR: el archivo final no existe o esta vacio ($label): $dst" >&2
    exit 1
  fi
  dst_size=$(stat -c%s "$dst")
  dst_hash=$(sha256sum "$dst" | awk '{print $1}')
  if [[ "$dst_size" != "$src_size" || "$dst_hash" != "$src_hash" ]]; then
    echo "ERROR: verificacion final fallida ($label) en $dst" >&2
    echo "  esperado: size=$src_size sha256=$src_hash" >&2
    echo "  obtenido: size=$dst_size sha256=$dst_hash" >&2
    exit 1
  fi
  echo "OK [$label] instalado y verificado:"
  echo "  Ruta:   $dst"
  echo "  Tamano: $dst_size bytes"
  echo "  SHA256: $dst_hash"
}

dest_3dsx="$base/Manga3DS.3dsx"
copy_and_verify "Manga3DS.3dsx" "$dest_3dsx" "3DSX"

OMITIR_CIA="${OMITIR_CIA:-0}"
if [[ "$OMITIR_CIA" == "1" ]]; then
  echo "AVISO: CIA omitida explicitamente por OMITIR_CIA=1."
else
  if [[ ! -s Manga3DS.cia ]]; then
    echo "ERROR: Manga3DS.cia no existe o esta vacio. Compila con: bash compilar-r11c.sh --cia" >&2
    exit 1
  fi
  mkdir -p "$SD/cias"
  dest_cia="$SD/cias/Manga3DS-0.2.0-R11C-DOWNLOAD-FINAL.cia"
  copy_and_verify "Manga3DS.cia" "$dest_cia" "CIA"

  # Mover CIAs anteriores de Manga3DS al respaldo para evitar instalar una vieja.
  shopt -s nullglob
  for old_cia in "$SD"/cias/Manga3DS*.cia; do
    if [[ "$old_cia" == "$dest_cia" ]]; then
      continue
    fi
    mv -f "$old_cia" "$backup/"
    echo "CIA anterior movida al respaldo: $old_cia -> $backup/"
  done
  shopt -u nullglob

  # Comprobacion final explicita de que la CIA nueva sigue presente en /cias/.
  if [[ ! -s "$dest_cia" ]]; then
    echo "ERROR: la CIA instalada desaparecio de $dest_cia" >&2
    exit 1
  fi
fi

sync
echo "=== Instalacion R11C-DOWNLOAD-FINAL completada y verificada ==="
echo "3DSX: $dest_3dsx"
if [[ "$OMITIR_CIA" != "1" ]]; then
  echo "CIA:  $SD/cias/Manga3DS-0.2.0-R11C-DOWNLOAD-FINAL.cia"
fi
echo "Title ID conservado: 000400000F4A7300 (datos persistentes intactos)."
echo "Validacion fisica en consola pendiente."
