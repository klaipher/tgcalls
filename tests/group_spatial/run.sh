#!/bin/sh
# Builds and runs the Spatial Voices host tests on the Mac against a built tg_owt: GroupSpatialTests.cpp, then
# GroupSpatialEchoTest.cpp. TG_OWT: the WebRTC fork's tree. TG_OWT_LIB: its libtg_owt.a. SANITIZE=address or
# SANITIZE=thread: only the first, instrumented.
set -e
# Every warning is an error; an implementation may leave a parameter of its interface unused. Library headers are system headers.
HERE="$(cd "$(dirname "$0")" && pwd)"
TGCALLS="$HERE/../../tgcalls"
OWT="${TG_OWT:-$HERE/../../../webrtc}"
LIB="${TG_OWT_LIB:-$HERE/../../../../core-xprojects/webrtc/build/arm64/libtg_owt.a}"
OUT="${TMPDIR:-/tmp}/tgcalls-group-spatial"
build() {
  xcrun clang++ -std=c++20 -O1 -g0 -DWEBRTC_MAC -DWEBRTC_POSIX -DNDEBUG -Wall -Wextra -Werror -Wno-unused-parameter \
    ${SANITIZE:+-fsanitize=$SANITIZE} -I"$TGCALLS" -isystem "$OWT" -isystem "$OWT/third_party/abseil-cpp" "$1" "$LIB" \
    -framework Foundation -framework CoreFoundation -framework AudioToolbox -framework CoreAudio -o "$2"
}
build "$HERE/GroupSpatialTests.cpp" "$OUT-tests"
"$OUT-tests"
if [ -z "$SANITIZE" ]; then
  build "$HERE/GroupSpatialEchoTest.cpp" "$OUT-echo"
  "$OUT-echo"
fi
