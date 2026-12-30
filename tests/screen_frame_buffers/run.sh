#!/bin/sh
# Host test (macOS) of the direct screen share's picture wrappers against real CoreVideo and VideoToolbox.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${TMPDIR:-/tmp}/tgcalls-screen_frame_buffers-tests"
xcrun clang++ -std=c++17 -fobjc-arc -Wall -Wextra -Werror -mmacosx-version-min=15.0 -I"$HERE/../../tgcalls" "$HERE/ScreenFrameBuffersTest.mm" \
    -framework CoreFoundation -framework CoreVideo -framework CoreMedia -framework VideoToolbox -framework IOSurface -o "$OUT"
"$OUT"
