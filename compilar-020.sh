#!/usr/bin/env bash
# Build native Manga3DS 0.2.0 only. No SD writes, no publishing.
set -euo pipefail
cd "$(dirname "$0")"
version='0.2.0'
export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
export DEVKITARM="${DEVKITARM:-$DEVKITPRO/devkitARM}"
export PATH="$PWD/.home-tools:$DEVKITPRO/tools/bin:$DEVKITARM/bin:$PATH"
clean=1
for arg in "$@"; do
  case "$arg" in
    --clean) clean=1 ;;
    --no-clean) clean=0 ;;
    --cia) : ;; # CIA and 3DSX are always generated.
    *) echo "Uso: $0 [--clean|--no-clean]" >&2; exit 2 ;;
  esac
done
[[ "${JOBS:-4}" =~ ^[1-9][0-9]*$ ]] || { echo 'JOBS debe ser un entero positivo' >&2; exit 2; }
test -f "$DEVKITARM/3ds_rules" || { echo "Falta devkitARM en $DEVKITARM" >&2; exit 1; }
grep -qF "#define BUILD_NAME \"$version\"" include/app/version.h || { echo 'Este script solo compila 0.2.0' >&2; exit 1; }
grep -qF "Manga3DS $version" Makefile || { echo 'Descripción de aplicación incorrecta' >&2; exit 1; }
grep -Eq '^[[:space:]]+UniqueId[[:space:]]*:[[:space:]]*0xF4A73([[:space:]]|$)' assets/cia/build-cia.rsf || { echo 'Title ID alterado' >&2; exit 1; }
bash tests/test_cia_rsf_ids.sh
if ! command -v makerom >/dev/null || ! command -v bannertool >/dev/null; then
  python3 tools_home.py
fi
command -v makerom >/dev/null
command -v bannertool >/dev/null
if ((clean)); then
  # Only generated files inside this verified R12 candidate, not other versions.
  rm -rf -- build
  rm -f -- Manga3DS.elf Manga3DS.3dsx Manga3DS.cia Manga3DS.smdh
fi
"$DEVKITARM/bin/arm-none-eabi-gcc" --version | sed -n '1p'
make -j"${JOBS:-4}" cia 2>&1 | tee 0.2.0-build.log
# Detect references to a different known edition. No object reuse across editions.
if grep -lE '(/R11C-FREEBUFF/|/R12-PREPARATION/|/toolchain-smoke-R11C/|/R12-NOCTURNE/|/R12B-NOCTURNE/|/R12-REBUILD/|/R12-NOCTURNE-POLISH/|/R12-NOCTURNE-IDENTITY/|/R12-NOCTURNE-FINAL/)' build/*.d 2>/dev/null; then
  echo 'ERROR: dependencias de otro árbol' >&2; exit 1
fi
test "$(head -c4 Manga3DS.3dsx)" = '3DSX'
test -s Manga3DS.elf && test -s Manga3DS.cia && test -s Manga3DS.smdh
grep -aqF "$version" Manga3DS.elf || { echo 'Versión ELF incorrecta' >&2; exit 1; }
strings -el Manga3DS.smdh | grep -F "$version" >/dev/null || { echo 'Versión SMDH incorrecta' >&2; exit 1; }
python3 check_cia.py
sha256sum Manga3DS.elf Manga3DS.3dsx Manga3DS.cia > 0.2.0.sha256
sha256sum -c 0.2.0.sha256
sha256sum Manga3DS.cia Manga3DS.3dsx > SHA256SUMS
printf '\nCompilación %s verificada: CIA y 3DSX; prueba en hardware aún requerida.\n' "$version"
