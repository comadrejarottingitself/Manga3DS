#!/usr/bin/env bash
# Compila Manga3DS 0.2.0-R11C-DOWNLOAD-FINAL desde limpio (elf, 3dsx y CIA) y
# verifica los hashes. Uso: bash compilar-r11c.sh [--cia] [--no-clean]
set -euo pipefail
cd "$(dirname "$0")"
export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
export DEVKITARM="${DEVKITPRO}/devkitARM"
export PATH="$DEVKITPRO/tools/bin:$DEVKITARM/bin:$PWD/.home-tools:$PATH"
test -f "$DEVKITARM/3ds_rules" || { echo "ERROR: Falta devkitARM en $DEVKITARM"; exit 1; }
test -f include/app/version.h || { echo "ERROR: Falta include/app/version.h"; exit 1; }
grep -q '0.2.0-R11C-DOWNLOAD-FINAL' include/app/version.h || {
  echo "ERROR: version.h no es 0.2.0-R11C-DOWNLOAD-FINAL"; exit 1; }
test -f assets/cia/build-cia.rsf || { echo "ERROR: Falta assets/cia/build-cia.rsf"; exit 1; }
grep -q 'UniqueId.*0xF4A73' assets/cia/build-cia.rsf || {
  echo "ERROR: Title ID 0xF4A73 alterado en build-cia.rsf"; exit 1; }

CLEAN=1
CIA=0
for arg in "$@"; do
  case "$arg" in
    --cia) CIA=1 ;;
    --no-clean) CLEAN=0 ;;
    *) echo "Uso: $0 [--cia] [--no-clean]"; exit 1 ;;
  esac
done

if [[ $CLEAN == 1 ]]; then
  echo "Build limpio: eliminando build/ ..."
  rm -rf build
fi
make -j"${JOBS:-4}" all 2>&1 | tee build-r11c.log

# Los .d generados no deben apuntar a otro arbol.
stale=$(grep -hoE '/[^ :]*Manga3DS[^ :]*' build/*.d 2>/dev/null \
  | grep -vF "$PWD/" | head -n 1 || true)
if [[ -n "$stale" ]]; then
  echo "ERROR: build reutiliza objetos de otro arbol: $stale"; exit 1
fi

test "$(head -c4 Manga3DS.3dsx)" = 3DSX || { echo "ERROR: Manga3DS.3dsx invalido"; exit 1; }
test -s Manga3DS.elf || { echo "ERROR: Manga3DS.elf vacio o inexistente"; exit 1; }
grep -qF '0.2.0-R11C-DOWNLOAD-FINAL' Manga3DS.elf || {
  echo "ERROR: El ELF no contiene el identificador 0.2.0-R11C-DOWNLOAD-FINAL"; exit 1; }
if ! strings -el Manga3DS.smdh | grep -qF '0.2.0-R11C-DOWNLOAD-FINAL'; then
  echo "ERROR: El banner SMDH no declara 0.2.0-R11C-DOWNLOAD-FINAL"; exit 1
fi

if [[ $CIA == 1 ]]; then
  bash compilar-home.sh
  test -s Manga3DS.cia || { echo "ERROR: Manga3DS.cia vacio o inexistente"; exit 1; }
  python3 check_cia.py
  sha256sum Manga3DS.elf Manga3DS.3dsx Manga3DS.cia > R11C.sha256
else
  sha256sum Manga3DS.elf Manga3DS.3dsx > R11C.sha256
fi
sha256sum -c R11C.sha256
echo "Listo: 0.2.0-R11C-DOWNLOAD-FINAL compilado y hashes verificados (R11C.sha256)."
