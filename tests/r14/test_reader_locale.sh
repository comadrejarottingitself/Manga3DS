#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d=$(mktemp -d);trap 'rm -rf "$d"' EXIT
g++ -std=c++11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Iinclude tests/r14/test_reader_locale.cpp -I../toolchain/rootfs2/opt/devkitpro/portlibs/3ds/include/freetype2 -l:libfreetype.so.6 -o "$d/probe"
ASAN_OPTIONS=detect_leaks=0 "$d/probe"
for s in test_prefs_button_context_utils test_button_text_layout test_go_to_page_confirm test_go_to_page_slider_utils test_reader_control_schemes test_reader_controls test_status_orientation; do
 bash "tests/$s.sh"
done
