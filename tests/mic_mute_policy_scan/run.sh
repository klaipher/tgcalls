#!/bin/sh
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${TMPDIR:-/tmp}/tgcalls-mic-mute-scan-tests"
xcrun clang++ -std=c++17 -Wall -Wextra -Werror "$HERE/MicMuteScanTest.cpp" -o "$OUT"
"$OUT"
