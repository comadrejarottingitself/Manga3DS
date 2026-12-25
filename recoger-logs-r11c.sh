#!/usr/bin/env bash
# Recoge los logs de Manga3DS en la microSD y resume las metricas R11C-DOWNLOAD-FINAL.
# Uso: SD=/media/usuario/SD bash recoger-logs-r11c.sh
set -euo pipefail
sd=${SD:-/media/comadreja/F03F-0EDC}
mountpoint -q "$sd" || { echo "ERROR: microSD sin montar en $sd"; exit 1; }
files=()
for d in 3ds/manga3ds config/manga3ds; do
  for f in r07.log r07_http.log r07_memory.log r09.log r09_bookview.log; do
    [[ -s "$sd/$d/$f" ]] && files+=("$d/$f")
  done
done
(( ${#files[@]} )) || {
  echo "Sin registros. Activa Logs de prueba en Ajustes y cierra la app tras descargar/leer."
  exit 1
}
out=$(mktemp "$HOME/Manga3DS-R11C-XXXXXXXX.tar.gz")
tar czf "$out" -C "$sd" "${files[@]}"
echo "$out"
python3 - "$out" <<'PY'
import sys, tarfile, re

with tarfile.open(sys.argv[1]) as tar:
    build = 'desconocido'
    all_text = []
    for item in tar:
        if not item.isfile():
            continue
        raw = tar.extractfile(item).read()
        txt = raw.decode('utf8', 'replace')
        all_text.append((item.name, raw, txt))
        for m in re.finditer(r'build=(\S+)', txt):
            build = m.group(1)
    print('Ultimo build declarado:', build)
    if build != '0.2.0-R11C-DOWNLOAD-FINAL':
        print('AVISO: el ultimo build no declara 0.2.0-R11C-DOWNLOAD-FINAL')

    queue_rows, ch_rows, page_rows, err_rows, count_rows = [], [], [], [], []
    nul_bad = 0
    for name, raw, txt in all_text:
        if b'\x00' in raw:
            print('AVISO: byte NUL detectado en', name)
        for line in txt.splitlines():
            if 'menu_http provider=menu_http' in line:
                nul_bad += 1
            if 'download_queue ' in line:
                queue_rows.append(line)
            if 'download_chapter ' in line:
                ch_rows.append(line)
            if 'download_page ' in line:
                page_rows.append(line)
            if 'download_error ' in line:
                err_rows.append(line)
            if 'download_count ' in line:
                count_rows.append(line)

    def fld(row, key, default='?'):
        m = re.search(r'\b' + re.escape(key) + r'=([^\s]+)', row)
        return m.group(1) if m else default

    print('Lineas menu_http concatenadas (historico/R10):', nul_bad)
    print('\n=== Errores explicitos (download_error, ultimos 20) ===')
    for r in err_rows[-20:]:
        print(' ', r)
    print('Total download_error:', len(err_rows))

    print('\n=== Cola de descarga (download_queue, ultimas 15) ===')
    for r in queue_rows[-15:]:
        print(' ', r)

    print('\n=== Capitulos (download_chapter, ultimos 15) ===')
    for r in ch_rows[-15:]:
        print(' ', r)

    if ch_rows:
        def sumf(rows, key):
            tot = 0
            for r in rows:
                v = fld(r, key, '0')
                if v.isdigit():
                    tot += int(v)
            return tot
        pages = sumf(ch_rows, 'pages')
        written = sumf(ch_rows, 'written')
        b = sumf(ch_rows, 'bytes')
        tot_ms = sumf(ch_rows, 'total_ms')
        print('\nTotales download_chapter (todos los registros):')
        print('  capitulos=%d paginas=%d written=%d bytes=%d total_ms=%d avg_s_pag=%.2f avg_kibs=%.1f' % (
            len(ch_rows), pages, written, b, tot_ms,
            (tot_ms / 1000.0 / pages) if pages else 0.0,
            (b * 1000.0 / 1024.0 / tot_ms) if tot_ms else 0.0))
        for k in ('resolve_ms', 'net_ms', 'val_ms', 'crc_ms', 'write_ms',
                  'w_calls', 'w_bytes', 'w_max_ms', 'w_max_bytes', 'w_wait_ms',
                  'drain_wait_ms', 'flush_ms', 'sync_ms', 'close_ms', 'verify_ms',
                  'rename_ms', 'ui_ms', 'seeks', 'new_conn', 'reused_conn'):
            print('  %-14s = %d' % (k, sumf(ch_rows, k)))
        opens = sum(1 for r in ch_rows if fld(r, 'result', '') == 'ok')
        print('  capitulos_ok  = %d' % opens)
        for r in ch_rows:
            st = fld(r, 'fail_stage', 'ok')
            if st != 'ok':
                print('  FALLO index=%s stage=%s errno=%s page=%s' % (
                    fld(r, 'index', '?'), st, fld(r, 'fail_errno', '?'), fld(r, 'fail_page', '?')))

    print('\n=== Diagnostico fail_stage=count (download_count, ultimas 30) ===')
    for r in count_rows[-30:]:
        print(' ', r)
    print('Total download_count:', len(count_rows))
    if not count_rows:
        print('  AVISO: sin lineas download_count (activa Logs de prueba y usa R11C).')

    contradictions = 0
    for r in ch_rows:
        st = fld(r, 'fail_stage', 'ok')
        if st == 'count':
            pages = fld(r, 'pages', '?')
            written = fld(r, 'written', '?')
            entries = fld(r, 'zip_entries', '?')
            if written == pages and entries == pages:
                contradictions += 1
                print('  CONTRADICCION count con written==pages==zip_entries:',
                      'ch=%s pages=%s written=%s zip_entries=%s fail_page=%s' % (
                          fld(r, 'ch', '?'), pages, written, entries,
                          fld(r, 'fail_page', '?')))
    print('Contradicciones fail_stage=count con todos los contadores completos:', contradictions)
    if ch_rows:
        ok_rows = [r for r in ch_rows if fld(r, 'fail_stage', 'ok') == 'ok']
        print('\nCapitulos con fail_stage=ok: %d de %d' % (len(ok_rows), len(ch_rows)))

    print('\n=== Muestra paginas (ultimas 10) ===')
    for r in page_rows[-10:]:
        print(' ', r)
PY
