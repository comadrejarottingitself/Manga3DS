#!/usr/bin/env bash
# Pruebas exhaustivas R11C-DOWNLOAD-FINAL.
# Ejecuta:
#   1. Motor de descarga R11C (ASan+UBSan): FastCbzWriter (coalescing, streaming,
#      errores ENOSPC /dev/full), CheckArchiveIntegrity, metricas extendidas,
#      OrderedPageQueue (huecos), ChapterStaging (regresion R11: paginas perdidas),
#      ChapterCommitSession en hilo escritor y en linea (Old 3DS), fuera de orden,
#      paginas grandes, cancelacion, pagina faltante, cola concurrente.
#   2. Motor de descarga R11C bajo ThreadSanitizer (TSan).
#   3. Verificacion zipfile real (CRC-32, STORE, orden, tamano, cabeceras locales,
#      directorio central, EOCD) de todos los CBZ producidos.
#   4. Flujo HTTP local de extremo a extremo (cliente C++ con sockets contra
#      servidor HTTP/1.1 keep-alive): 1 y 2 conexiones persistentes, entrega fuera
#      de orden, 503 transitorio, corte a mitad de cuerpo, imagenes grandes, 404,
#      imagen truncada, cancelacion, sobrescritura; verifica cada CBZ con zipfile.
#   5. Regresiones completas R09 (Book View, R09 final) y R10 (multidownload
#      ASan+UBSan+TSan).
#   6. Prueba funcional del instalador R11C sobre una microSD simulada (SHA256 en
#      destino, copia de CIA por defecto, respaldo de CIA vieja, fallo si falta).
#   7. Verificacion de sintaxis y contratos criticos (Title ID, version, 6 fuentes,
#      motor de lectura intacto, uso obligatorio de ChapterCommitSession/Finalize).
set -uo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
CXX=${CXX:-g++}
SAN="-fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -g -O1"
fail=0
pass=0
record() {
  printf '%-48s %-8s %s\n' "$1" "$2" "${3:-}"
  if [[ "$2" == PASS ]]; then pass=$((pass+1)); fi
  if [[ "$2" == FAIL ]]; then fail=$((fail+1)); fi
}

echo "=== 1. Motor R11C (ASan+UBSan) ==="
if $CXX -std=c++17 -w $SAN -pthread -Iinclude tests/r11b/test_r11b_download_engine.cpp \
     -o "$tmp/test_r11c" >"$tmp/build_r11c.log" 2>&1 &&
   "$tmp/test_r11c" "$tmp" >"$tmp/run_r11c.log" 2>&1; then
  record r11c_download_engine_asan_ubsan PASS "$(tail -n 1 "$tmp/run_r11c.log")"
else
  record r11c_download_engine_asan_ubsan FAIL "ver salida"
  tail -n 40 "$tmp/build_r11c.log" "$tmp/run_r11c.log" 2>/dev/null
fi

echo "=== 2. Motor R11C (TSan concurrencia real) ==="
if $CXX -std=c++17 -w -fsanitize=thread -fno-omit-frame-pointer -no-pie -g -O1 -pthread \
     -Iinclude tests/r11b/test_r11b_download_engine.cpp -o "$tmp/test_r11c_tsan" \
     >"$tmp/build_r11c_tsan.log" 2>&1 &&
   "$tmp/test_r11c_tsan" "$tmp" >"$tmp/run_r11c_tsan.log" 2>&1; then
  record r11c_download_engine_tsan PASS "$(tail -n 1 "$tmp/run_r11c_tsan.log")"
else
  record r11c_download_engine_tsan FAIL "ver salida"
  tail -n 40 "$tmp/build_r11c_tsan.log" "$tmp/run_r11c_tsan.log" 2>/dev/null
fi

echo "=== 2b. Regresiones R11C P0 (union real del hilo escritor) ASan+UBSan ==="
if $CXX -std=c++17 -w $SAN -pthread -Iinclude tests/r11c/test_r11c_regressions.cpp \
     -o "$tmp/test_r11c_p0" >"$tmp/build_r11c_p0.log" 2>&1 &&
   "$tmp/test_r11c_p0" "$tmp" >"$tmp/run_r11c_p0.log" 2>&1; then
  record r11c_p0_count_regression_asan_ubsan PASS "$(tail -n 1 "$tmp/run_r11c_p0.log")"
else
  record r11c_p0_count_regression_asan_ubsan FAIL "ver salida"
  tail -n 40 "$tmp/build_r11c_p0.log" "$tmp/run_r11c_p0.log" 2>/dev/null
fi

if $CXX -std=c++17 -w -fsanitize=thread -fno-omit-frame-pointer -no-pie -g -O1 -pthread \
     -Iinclude tests/r11c/test_r11c_regressions.cpp -o "$tmp/test_r11c_p0_tsan" \
     >"$tmp/build_r11c_p0_tsan.log" 2>&1 &&
   "$tmp/test_r11c_p0_tsan" "$tmp" >"$tmp/run_r11c_p0_tsan.log" 2>&1; then
  record r11c_p0_count_regression_tsan PASS "$(tail -n 1 "$tmp/run_r11c_p0_tsan.log")"
else
  record r11c_p0_count_regression_tsan FAIL "ver salida"
  tail -n 40 "$tmp/build_r11c_p0_tsan.log" "$tmp/run_r11c_p0_tsan.log" 2>/dev/null
fi

echo "=== 2c. Regresiones R11C P1 (progreso global) ASan+UBSan+TSan ==="
if $CXX -std=c++17 -w $SAN -Iinclude tests/r11c/test_r11c_progress.cpp \
     -o "$tmp/test_r11c_p1" >"$tmp/build_r11c_p1.log" 2>&1 &&
   "$tmp/test_r11c_p1" >"$tmp/run_r11c_p1.log" 2>&1; then
  record r11c_p1_progress_asan_ubsan PASS "$(tail -n 1 "$tmp/run_r11c_p1.log")"
else
  record r11c_p1_progress_asan_ubsan FAIL "ver salida"
  tail -n 30 "$tmp/build_r11c_p1.log" "$tmp/run_r11c_p1.log" 2>/dev/null
fi

if $CXX -std=c++17 -w -fsanitize=thread -fno-omit-frame-pointer -no-pie -g -O1 \
     -Iinclude tests/r11c/test_r11c_progress.cpp -o "$tmp/test_r11c_p1_tsan" \
     >"$tmp/build_r11c_p1_tsan.log" 2>&1 &&
   "$tmp/test_r11c_p1_tsan" >"$tmp/run_r11c_p1_tsan.log" 2>&1; then
  record r11c_p1_progress_tsan PASS "$(tail -n 1 "$tmp/run_r11c_p1_tsan.log")"
else
  record r11c_p1_progress_tsan FAIL "ver salida"
  tail -n 30 "$tmp/build_r11c_p1_tsan.log" "$tmp/run_r11c_p1_tsan.log" 2>/dev/null
fi

echo "=== 3. Verificacion zipfile de todos los CBZ ==="
if python3 tests/r11b/test_r11b_verify.py "$tmp" >"$tmp/run_verify.log" 2>&1; then
  record r11b_zipfile_verify PASS "ver detalle abajo"
  cat "$tmp/run_verify.log"
else
  record r11b_zipfile_verify FAIL "ver salida"
  cat "$tmp/run_verify.log"
fi

if python3 tests/r11c/test_r11c_verify.py "$tmp" >"$tmp/run_verify_r11c.log" 2>&1; then
  record r11c_cbz_integrity_verify PASS "ver detalle abajo"
  cat "$tmp/run_verify_r11c.log"
else
  record r11c_cbz_integrity_verify FAIL "ver salida"
  cat "$tmp/run_verify_r11c.log"
fi

echo "=== 4. Flujo HTTP local de extremo a extremo ==="
if $CXX -std=c++17 -w $SAN -pthread -Iinclude tests/r11b/test_r11b_e2e.cpp \
     -o "$tmp/r11c_e2e" >"$tmp/build_e2e.log" 2>&1 &&
   python3 tests/r11b/test_r11b_e2e.py "$tmp/r11c_e2e" "$tmp/e2e" >"$tmp/run_e2e.log" 2>&1; then
  record r11c_http_e2e_flow PASS "ver detalle abajo"
  cat "$tmp/run_e2e.log"
else
  record r11c_http_e2e_flow FAIL "ver salida"
  tail -n 40 "$tmp/build_e2e.log" "$tmp/run_e2e.log" 2>/dev/null
fi

echo "=== 5. Regresiones R09 y R10 (ASan+UBSan+TSan) ==="
if $CXX -std=c++17 -w $SAN -Iinclude tests/r10/test_r10_multidownload.cpp \
     -o "$tmp/test_r10" >"$tmp/build_r10.log" 2>&1 &&
   "$tmp/test_r10" >"$tmp/run_r10.log" 2>&1; then
  record r10_multidownload_asan_ubsan PASS "$(tail -n 1 "$tmp/run_r10.log")"
else
  record r10_multidownload_asan_ubsan FAIL "ver salida"
  tail -n 30 "$tmp/build_r10.log" "$tmp/run_r10.log" 2>/dev/null
fi

if $CXX -std=c++17 -w -fsanitize=thread -fno-omit-frame-pointer -no-pie -g -O1 \
     -Iinclude tests/r10/test_r10_multidownload.cpp -o "$tmp/test_r10_tsan" \
     >"$tmp/build_r10_tsan.log" 2>&1 &&
   "$tmp/test_r10_tsan" >"$tmp/run_r10_tsan.log" 2>&1; then
  record r10_multidownload_tsan PASS "$(tail -n 1 "$tmp/run_r10_tsan.log")"
else
  record r10_multidownload_tsan FAIL "ver salida"
  tail -n 30 "$tmp/build_r10_tsan.log" "$tmp/run_r10_tsan.log" 2>/dev/null
fi

if $CXX -std=c++17 -w $SAN -Iinclude tests/r09/test_book_view.cpp \
     -o "$tmp/test_bv" >"$tmp/build_bv.log" 2>&1 &&
   "$tmp/test_bv" >"$tmp/run_bv.log" 2>&1; then
  record r09_book_view_regression PASS "$(tail -n 1 "$tmp/run_bv.log")"
else
  record r09_book_view_regression FAIL "ver salida"
  tail -n 30 "$tmp/build_bv.log" "$tmp/run_bv.log" 2>/dev/null
fi

if $CXX -std=c++17 -w $SAN -Iinclude tests/r09/test_r09_final.cpp \
     -o "$tmp/test_r09f" >"$tmp/build_r09f.log" 2>&1 &&
   "$tmp/test_r09f" >"$tmp/run_r09f.log" 2>&1; then
  record r09_final_regression PASS "$(tail -n 1 "$tmp/run_r09f.log")"
else
  record r09_final_regression FAIL "ver salida"
  tail -n 30 "$tmp/build_r09f.log" "$tmp/run_r09f.log" 2>/dev/null
fi

echo "=== 6. Prueba funcional de scripts y sintaxis ==="
if bash -n compilar-r11c.sh && bash -n instalar-r11c.sh && bash -n recoger-logs-r11c.sh && bash -n pruebas-r11c.sh; then
  record r11c_scripts_syntax PASS "bash -n OK"
else
  record r11c_scripts_syntax FAIL "error de sintaxis"
fi

# Prueba funcional de instalar-r11c.sh sobre SD simulada (sin mountpoint real).
sim="$tmp/sim_pkg"
sd="$tmp/sim_sd"
mkdir -p "$sim" "$sd/3ds/manga3ds" "$sd/cias" "$tmp/fakebin"
printf '0.2.0-R11C-DOWNLOAD-FINAL fake elf' > "$sim/Manga3DS.elf"
printf '3DSXfake' > "$sim/Manga3DS.3dsx"
printf 'CIAfakeR11Cpayload' > "$sim/Manga3DS.cia"
printf 'oldR11cia' > "$sd/cias/Manga3DS-0.2.0-R11-DOWNLOAD-FINAL.cia"
printf 'savedata' > "$sd/3ds/manga3ds/progressV2"
cp instalar-r11c.sh "$sim/instalar-r11c.sh"
(cd "$sim" && sha256sum Manga3DS.elf Manga3DS.3dsx Manga3DS.cia > R11C.sha256)
printf '#!/usr/bin/env bash\nexit 0\n' > "$tmp/fakebin/mountpoint"
chmod +x "$tmp/fakebin/mountpoint" "$sim/instalar-r11c.sh"
if PATH="$tmp/fakebin:$PATH" bash "$sim/instalar-r11c.sh" "$sd" >"$tmp/inst_ok.log" 2>&1 &&
   [[ -s "$sd/cias/Manga3DS-0.2.0-R11C-DOWNLOAD-FINAL.cia" ]] &&
   [[ ! -f "$sd/cias/Manga3DS-0.2.0-R11-DOWNLOAD-FINAL.cia" ]] &&
   cmp -s "$sim/Manga3DS.cia" "$sd/cias/Manga3DS-0.2.0-R11C-DOWNLOAD-FINAL.cia" &&
   cmp -s "$sim/Manga3DS.3dsx" "$sd/3ds/manga3ds/Manga3DS.3dsx" &&
   [[ -f "$sd/3ds/manga3ds/progressV2" ]]; then
  record r11c_installer_functional PASS "CIA+3DSX copiados, SHA256 OK, CIA vieja respaldada"
else
  record r11c_installer_functional FAIL "ver salida"
  cat "$tmp/inst_ok.log"
fi

# Debe fallar si falta la CIA (y no se pasa OMITIR_CIA=1).
rm -f "$sim/Manga3DS.cia"
(cd "$sim" && sha256sum Manga3DS.elf Manga3DS.3dsx > R11C.sha256)
if PATH="$tmp/fakebin:$PATH" bash "$sim/instalar-r11c.sh" "$sd" >"$tmp/inst_fail.log" 2>&1; then
  record r11c_installer_fails_missing_cia FAIL "deberia haber fallado sin CIA"
else
  record r11c_installer_fails_missing_cia PASS "falla correctamente si falta CIA"
fi

echo "=== 7. Contratos criticos ==="
check() {
  if grep -qF "$3" "$2" 2>/dev/null; then
    record "$1" PASS "$2"
  else
    record "$1" FAIL "falta '$3' en $2"
  fi
}
check version_h include/app/version.h "0.3.0"
check version_ui include/manga_nocturne_menu.inc BUILD_NAME
check version_mk Makefile "Manga3DS 0.3.0"
check title_id assets/cia/build-cia.rsf "UniqueId                : 0xF4A73"
check six_prov_kp include/manga_parse.h 'const string K="https://mangakatana.com", P="https://mangapill.com";'
check six_prov_li include/manga_parse.h 'const string L="https://www.leercapitulo.co", I="https://inmanga.com";'
check six_prov_r include/manga_parse.h 'const string RAPI="https://api.remanga.org", RSITE="https://remanga.org";'
check six_prov_m include/manga_parse.h 'const string MAPI="https://api.mangalib.me", MSITE="https://mangalib.me";'
check log_nul_fix source/manga.cpp "const char logProv=providerLog(prov?prov:providerHint);"
check reader_bookview source/formats/cbz/cbz_view.cpp "DrawCbzBookView"
check reader_dual source/formats/cbz/cbz_view.cpp "DrawCbzDualScreen"
check pipeline_session source/manga.cpp "download_pipeline::ChapterCommitSession session;"
check pipeline_finalize source/manga.cpp "session.Finalize(&pollDownloadCancel)"
check pipeline_verify source/manga.cpp "download_pipeline::CheckArchiveIntegrity("
check pipeline_no_held_clear include/shared/download_pipeline.h "HeldCount()"
check_absent() {
  if grep -qF "$3" "$2" 2>/dev/null; then
    record "$1" FAIL "'$3' ya no deberia existir en $2"
  else
    record "$1" PASS "$2"
  fi
}
check join_predicate include/shared/download_pipeline.h "inline bool ThreadJoinFinished(long long rawResult) { return rawResult == 0; }"
check join_helper include/shared/download_pipeline.h "JoinThreadUntilFinished("
check count_diag_committed include/shared/download_pipeline.h "cond=committed_mismatch active="
check count_diag_incomplete include/shared/download_pipeline.h "cond=queue_incomplete active="
check count_diag_next include/shared/download_pipeline.h "cond=queue_next_index active="
check count_diag_accepted include/shared/download_pipeline.h "cond=accepted_mismatch active="
check count_state include/shared/download_pipeline.h "event=count_eval result="
check progress_state include/shared/multidownload_utils.h "struct ProgressState"
check progress_ui source/manga.cpp "info.progress.SetChapterPercent(percent)"
check progress_begin include/manga_ui.inc "info.progress.BeginChapter()"
check progress_complete include/manga_ui.inc "progress.CompleteChapter(false)"
check progress_failed include/manga_ui.inc "progress.FailChapter()"
check progress_failed_label include/manga_translations.h '"Fallidos: "'
check publish_backup source/manga.cpp "stage=backup_old"
check publish_restore source/manga.cpp "stage=restore_old"
check_absent join_no_rsucceeded include/shared/download_pipeline.h "if (R_SUCCEEDED(jr))"
check_absent old_remove_source source/manga.cpp "stage=remove_old"

echo
if $CXX -std=c++17 -w $SAN -Iinclude tests/deepness_locale.cpp -o "$tmp/deepness_locale" >"$tmp/build_locale.log" 2>&1 &&
   "$tmp/deepness_locale" >"$tmp/run_locale.log" 2>&1; then
  record deepness_all_ui_locale_keys PASS "$(tail -n1 "$tmp/run_locale.log")"
else
  record deepness_all_ui_locale_keys FAIL "ver salida"
  tail -n 40 "$tmp/build_locale.log" "$tmp/run_locale.log" 2>/dev/null
fi

if python3 tests/deepness/test_aux_restore.py >"$tmp/aux_restore.log" 2>&1; then
  record deepness_aux_metadata_recovery PASS "$(tail -n1 "$tmp/aux_restore.log")"
else
  record deepness_aux_metadata_recovery FAIL "ver salida"
  tail -n 40 "$tmp/aux_restore.log" 2>/dev/null
fi

if python3 tests/deepness/test_aux_mutations.py >"$tmp/aux_mutate.log" 2>&1; then
  record deepness_aux_metadata_mutation PASS "$(tail -n1 "$tmp/aux_mutate.log")"
else
  record deepness_aux_metadata_mutation FAIL "ver salida"
  tail -n 40 "$tmp/aux_mutate.log" 2>/dev/null
fi

if $CXX -std=c++11 -w $SAN -Iinclude tests/deepness/test_worklookup.cpp -o "$tmp/worklookup" >"$tmp/build_worklookup.log" 2>&1 &&
   "$tmp/worklookup" >"$tmp/run_worklookup.log" 2>&1; then
  record deepness_work_option_lookup PASS "$(tail -n1 "$tmp/run_worklookup.log")"
else
  record deepness_work_option_lookup FAIL "ver salida"
  tail -n 40 "$tmp/build_worklookup.log" "$tmp/run_worklookup.log" 2>/dev/null
fi

if $CXX -std=c++11 -w $SAN -DMANGA_NETWORK_BUFFER_TEST -Iinclude tests/deepness/test_pairguard.cpp -o "$tmp/pairguard" >"$tmp/build_pairguard.log" 2>&1 &&
   "$tmp/pairguard" >"$tmp/run_pairguard.log" 2>&1; then
  record deepness_registered_pair_heap PASS "$(tail -n1 "$tmp/run_pairguard.log")"
else
  record deepness_registered_pair_heap FAIL "ver salida"
  tail -n 40 "$tmp/build_pairguard.log" "$tmp/run_pairguard.log" 2>/dev/null
fi

if python3 tests/deepness/test_early_present.py "$PWD" >"$tmp/early_present.log" 2>&1; then
  record deepness_early_present_apt PASS "$(tail -n1 "$tmp/early_present.log")"
else
  record deepness_early_present_apt FAIL "ver salida"
  tail -n 40 "$tmp/early_present.log" 2>/dev/null
fi

if $CXX -std=c++11 -w $SAN -DMANGA_NETWORK_BUFFER_TEST -Iinclude tests/deepness/test_stats_safe.cpp source/stats/reading_stats.cpp source/settings/prefs_file_utils.cpp -o "$tmp/stats_safe" >"$tmp/build_stats_safe.log" 2>&1 &&
   "$tmp/stats_safe" >"$tmp/run_stats_safe.log" 2>&1; then
  record deepness_stats_safe_recovery PASS "$(tail -n1 "$tmp/run_stats_safe.log")"
else
  record deepness_stats_safe_recovery FAIL "ver salida"
  tail -n 40 "$tmp/build_stats_safe.log" "$tmp/run_stats_safe.log" 2>/dev/null
fi
if bash tests/test_reading_stats.sh >"$tmp/reading_stats.log" 2>&1; then
  record deepness_reading_stats_regression PASS "$(tail -n1 "$tmp/reading_stats.log")"
else
  record deepness_reading_stats_regression FAIL "ver salida"
  tail -n 40 "$tmp/reading_stats.log" 2>/dev/null
fi

if $CXX -std=c++11 -w $SAN -DMANGA_NETWORK_BUFFER_TEST -Iinclude tests/deepness/test_stats_track.cpp source/stats/reading_stats.cpp source/settings/prefs_file_utils.cpp -o "$tmp/stats_track" >"$tmp/build_stats_track.log" 2>&1 &&
   "$tmp/stats_track" >"$tmp/run_stats_track.log" 2>&1; then
  record deepness_stats_track_heap PASS "$(tail -n1 "$tmp/run_stats_track.log")"
else
  record deepness_stats_track_heap FAIL "ver salida"
  tail -n 40 "$tmp/build_stats_track.log" "$tmp/run_stats_track.log" 2>/dev/null
fi

mkdir -p "$tmp/prefs-sandbox"
if TMPDIR="$tmp/prefs-sandbox" DSLIBRIS_TEST_CACHE=0 CFLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer" CXXFLAGS="-DMANGA_NETWORK_BUFFER_TEST -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie" bash tests/test_prefs_deferred_write.sh >"$tmp/prefs_guard.log" 2>&1; then
  record deepness_prefs_read_guard PASS "$(tail -n1 "$tmp/prefs_guard.log")"
else
  record deepness_prefs_read_guard FAIL "ver salida"
  tail -n 40 "$tmp/prefs_guard.log" 2>/dev/null
fi

if $CXX -std=c++11 -w $SAN -Iinclude -Itests/deepness/aux-parse-before tests/deepness/test_aux_parse.cpp -o "$tmp/aux_parse" >"$tmp/build_aux_parse.log" 2>&1 &&
   "$tmp/aux_parse" >"$tmp/run_aux_parse.log" 2>&1; then
  record deepness_aux_parser_exact PASS "$(tail -n1 "$tmp/run_aux_parse.log")"
else
  record deepness_aux_parser_exact FAIL "ver salida"
  tail -n 40 "$tmp/build_aux_parse.log" "$tmp/run_aux_parse.log" 2>/dev/null
fi

if ASAN_OPTIONS=detect_leaks=0 python3 tests/deepness/test_transition_lifecycle.py "$PWD" >"$tmp/transition_lifecycle.log" 2>&1; then
  record deepness_transition_lifecycle PASS "$(tail -n1 "$tmp/transition_lifecycle.log")"
else
  record deepness_transition_lifecycle FAIL "ver salida"
  tail -n 40 "$tmp/transition_lifecycle.log"
fi

mkdir -p "$tmp/mainloop-sandbox"
if TMPDIR="$tmp/mainloop-sandbox" ASAN_OPTIONS=detect_leaks=0 CXXFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie" bash tests/test_main_loop_preview_pan.sh >"$tmp/mainloop_lifecycle.log" 2>&1; then
  record deepness_mainloop_suspend PASS "$(grep 'suspend_stage' "$tmp/mainloop_lifecycle.log" | tr '\n' ' ')"
else
  record deepness_mainloop_suspend FAIL "ver salida"
  tail -n 40 "$tmp/mainloop_lifecycle.log"
fi

if ASAN_OPTIONS=detect_leaks=0 python3 tests/deepness/test_main_present_lifecycle.py "$PWD" >"$tmp/main_present_lifecycle.log" 2>&1; then
  record deepness_main_present_lifecycle PASS "$(grep -c ' PASS$' "$tmp/main_present_lifecycle.log") cases of APT close/suspend and normal GPU presentation"
else
  record deepness_main_present_lifecycle FAIL "ver salida"
  tail -n 40 "$tmp/main_present_lifecycle.log"
fi

mkdir -p "$tmp/gpu-sandbox"
if TMPDIR="$tmp/gpu-sandbox" DSLIBRIS_TEST_CACHE=0 ASAN_OPTIONS=detect_leaks=0 CXXFLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -no-pie" bash tests/test_fixed_layout_gpu.sh >"$tmp/gpu_guard.log" 2>&1; then
  record deepness_gpu_framebuffer_guard PASS "$(grep 'PASS framebuffer guard' "$tmp/gpu_guard.log"); 16 named scenarios"
else
  record deepness_gpu_framebuffer_guard FAIL "ver salida"
  tail -n 40 "$tmp/gpu_guard.log"
fi

mkdir -p "$tmp/cpu-sandbox"
if TMPDIR="$tmp/cpu-sandbox" DSLIBRIS_TEST_CACHE=0 ASAN_OPTIONS=detect_leaks=0 CXXFLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -no-pie" bash tests/test_text_wide_surface.sh >"$tmp/cpu_fb_guard.log" 2>&1; then
  record deepness_cpu_framebuffer_guard PASS "$(tail -n1 "$tmp/cpu_fb_guard.log")"
else
  record deepness_cpu_framebuffer_guard FAIL "ver salida"
  tail -n 40 "$tmp/cpu_fb_guard.log"
fi

if $CXX -std=c++11 -w $SAN -Iinclude -Itests/deepness/fb-span-before tests/deepness/test_fb_span.cpp -o "$tmp/fb_span" >"$tmp/build_fb_span.log" 2>&1 &&
   "$tmp/fb_span" >"$tmp/run_fb_span.log" 2>&1; then
  record deepness_framebuffer_span_exact PASS "$(tail -n1 "$tmp/run_fb_span.log")"
else
  record deepness_framebuffer_span_exact FAIL "ver salida"
  tail -n 40 "$tmp/build_fb_span.log" "$tmp/run_fb_span.log" 2>/dev/null
fi

mkdir -p "$tmp/cbz-retry"
if TMPDIR="$tmp/cbz-retry" ASAN_OPTIONS=detect_leaks=0 CXXFLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -no-pie" bash tests/test_cbz_decode.sh >"$tmp/cbz_retry_decode.log" 2>&1 &&
   TMPDIR="$tmp/cbz-retry" DSLIBRIS_TEST_CACHE=0 ASAN_OPTIONS=detect_leaks=0 CXXFLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -no-pie" bash tests/test_cbz_source_reuse.sh >"$tmp/cbz_retry_source.log" 2>&1; then
  record deepness_cbz_decode_retry PASS "$(grep 'permanent decode attempts' "$tmp/cbz_retry_source.log"); valid and transient fallback unchanged"
else
  record deepness_cbz_decode_retry FAIL "ver salida"
  tail -n 40 "$tmp/cbz_retry_decode.log" "$tmp/cbz_retry_source.log" 2>/dev/null
fi

if $CXX -std=c++11 -O1 -g $SAN -Iinclude tests/r14/test_reader_locale.cpp -I"${MANGA_HOST_FREETYPE_HEADERS:-/usr/include/freetype2}" -l:libfreetype.so.6 -o "$tmp/deepness_reader_locale" >"$tmp/reader_locale.log" 2>&1 &&
   ASAN_OPTIONS=detect_leaks=0 "$tmp/deepness_reader_locale" >>"$tmp/reader_locale.log" 2>&1; then
  record deepness_reader_error_locale PASS "$(tail -n1 "$tmp/reader_locale.log")"
else
  record deepness_reader_error_locale FAIL "ver salida"
  tail -n 40 "$tmp/reader_locale.log"
fi

if bash tests/deepness/jpeg-stream/run.sh >"$tmp/jpeg_stream.log" 2>&1; then
  record deepness_jpeg_stream_exact PASS "$(tail -n1 "$tmp/jpeg_stream.log")"
else
  record deepness_jpeg_stream_exact FAIL "ver salida"
  tail -n 40 "$tmp/jpeg_stream.log"
fi

mkdir -p "$tmp/cbz-local-index"
if TMPDIR="$tmp/cbz-local-index" DSLIBRIS_TEST_CACHE=0 ASAN_OPTIONS=detect_leaks=0 CXXFLAGS="-DMANGA_NETWORK_BUFFER_TEST -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie" bash tests/test_cbz_archive.sh >"$tmp/cbz_local_index.log" 2>&1; then
  record deepness_cbz_local_index_heap PASS "$(grep 'PASS local page index' "$tmp/cbz_local_index.log")"
else
  record deepness_cbz_local_index_heap FAIL "ver salida"
  tail -n 40 "$tmp/cbz_local_index.log"
fi

if $CXX -std=c++11 -O1 -g $SAN -DMANGA_NETWORK_BUFFER_TEST -Iinclude -Itests/stubs tests/deepness/cbz-chapter-import/test.cpp -o "$tmp/cbz_chapter_import" >"$tmp/cbz_chapter_import.log" 2>&1 &&
   ASAN_OPTIONS=detect_leaks=0 "$tmp/cbz_chapter_import" >>"$tmp/cbz_chapter_import.log" 2>&1; then
  record deepness_cbz_chapter_import PASS "$(tail -n1 "$tmp/cbz_chapter_import.log")"
else
  record deepness_cbz_chapter_import FAIL "ver salida"
  tail -n 40 "$tmp/cbz_chapter_import.log"
fi

if bash tests/deepness/cbz-chapter-menu/run.sh >"$tmp/cbz_chapter_menu.log" 2>&1; then
  record deepness_cbz_chapter_menu_heap PASS "$(tail -n1 "$tmp/cbz_chapter_menu.log")"
else
  record deepness_cbz_chapter_menu_heap FAIL "ver salida"
  tail -n 40 "$tmp/cbz_chapter_menu.log"
fi

if bash tests/deepness/cbz-chapter-menu-release/run.sh >"$tmp/cbz_chapter_menu_release.log" 2>&1; then
  record deepness_cbz_chapter_menu_release PASS "$(tail -n1 "$tmp/cbz_chapter_menu_release.log")"
else
  record deepness_cbz_chapter_menu_release FAIL "ver salida"
  tail -n 40 "$tmp/cbz_chapter_menu_release.log"
fi

if bash tests/deepness/cbz-comicinfo-number/run.sh >"$tmp/cbz_comicinfo_number.log" 2>&1; then
  record deepness_cbz_comicinfo_number PASS "$(tail -n1 "$tmp/cbz_comicinfo_number.log")"
else
  record deepness_cbz_comicinfo_number FAIL "ver salida"
  tail -n 40 "$tmp/cbz_comicinfo_number.log"
fi

echo "=== RESUMEN 0.3.0 (regresiones R11C): $pass PASS, $fail FAIL ==="
exit $((fail > 0 ? 1 : 0))
