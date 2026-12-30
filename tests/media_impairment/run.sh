#!/bin/sh
# Builds and runs the CLI testbench's pure units on the host (no WebRTC): the media impairment model
# and the quality-report parser. The same sources are the Bazel cc_test
# //submodules/TgVoipWebrtc/tgcalls/tools/cli:media_impairment_test.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
CLI="$HERE/../../tools/cli"
OUT="${TMPDIR:-/tmp}/tgcalls-media-impairment-tests"
xcrun clang++ -std=c++17 -Wall -Wextra -Werror -mmacosx-version-min=15.0 -I"$CLI" -I"$HERE/../../tgcalls" \
  "$CLI/media_impairment_test.cpp" "$CLI/media_impairment.cpp" "$CLI/quality_report.cpp" \
  "$HERE/../../tgcalls/third-party/json11.cpp" -o "$OUT"
"$OUT"
