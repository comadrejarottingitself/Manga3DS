#!/bin/bash
set -eu
cd "$(dirname "$0")/../.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
HOST_CURL="${HOST_CURL:-$HOME/3ds-tools/host-curl}"
CURL_FLAGS=()
if [ -d "$HOST_CURL/usr/include/x86_64-linux-gnu" ]; then
  CURL_FLAGS=(-I"$HOST_CURL/usr/include/x86_64-linux-gnu" -L"$HOST_CURL/lib")
fi
g++ -std=c++11 -O1 -g -ffunction-sections -fdata-sections -Wl,--gc-sections \
  -Itests/audit09 -Iinclude -Ithird_party/minizip/include -Ithird_party/stb \
  "${CURL_FLAGS[@]}" ${CXXFLAGS:-} tests/audit09/test.cpp -lcurl -o "$d/test"
(cd "$d" && LD_LIBRARY_PATH="$HOST_CURL/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" ./test)
