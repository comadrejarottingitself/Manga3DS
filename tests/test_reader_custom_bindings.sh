#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/test_build.sh"

build_test test_reader_custom_bindings \
  "$TEST_ROOT/tests/test_reader_custom_bindings.cpp" \
  "$TEST_ROOT/source/reader/reader_custom_bindings.cpp"
