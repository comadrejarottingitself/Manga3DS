#!/bin/bash
set -eu
cd "$(dirname "$0")/../.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
file=source/formats/common/fixed_layout_surface.cpp
sed -e 's/namespace fixed_layout_blit_utils/namespace reference/' -e 's/const bool eligible=/const bool eligible=false \&\& /' "${REFERENCE:-$file}" >"$work/ref.cpp"
g++ -std=c++11 -O3 -Iinclude tests/r05/motion.cpp "$work/ref.cpp" "$file" -o "$work/check"
"$work/check"
