#!/usr/bin/env bash
set -euo pipefail
sd=${SD:-${1:-}}
[[ -n "$sd" && -d "$sd" ]] && mountpoint -q "$sd" || { echo "Uso: $0 /ruta/microSD"; exit 1; }
files=()
for d in 3ds/manga3ds config/manga3ds; do
 for f in r07.log r07_http.log r07_memory.log r09.log r09_bookview.log; do
  [[ -s "$sd/$d/$f" ]] && files+=("$d/$f")
 done
done
(( ${#files[@]} )) || { echo "Activa Logs de prueba en Ajustes y cierra Manga3DS normalmente."; exit 1; }
out=$(mktemp "$HOME/Manga3DS-0.2.5-logs-XXXXXXXX.tar.gz")
tar -czf "$out" -C "$sd" "${files[@]}"
echo "$out"
echo "Revisa y elimina datos personales antes de compartir el archivo."
echo "Identificadores de build (últimos registros, pueden incluir sesiones previas):"
for f in "${files[@]}"; do grep -a 'build=' "$sd/$f" | tail -2 || true; done
echo "Muestras del render nativo (contextos 0-4 pestañas, 5 capítulos; heap no es RAM total):"
for f in "${files[@]}"; do grep -a 'nocturne_ui ' "$sd/$f" | tail -15 || true; done
