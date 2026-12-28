#!/bin/sh
# Builds and runs SocketPriorityTests.cpp on the Mac: the fork's physical_socket_server.cc from source (it carries the
# hook) against the rest of a built tg_owt. TG_OWT: the WebRTC fork's tree. TG_OWT_LIB: its libtg_owt.a.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
TGCALLS="$HERE/../../tgcalls"
OWT="${TG_OWT:-$HERE/../../../webrtc}"
LIB="${TG_OWT_LIB:-$HERE/../../../../core-xprojects/webrtc/build/arm64/libtg_owt.a}"
OUT="${TMPDIR:-/tmp}/tgcalls-socket-priority-tests"
xcrun clang++ -std=c++20 -O1 -DWEBRTC_MAC -DWEBRTC_POSIX -DNDEBUG -Wno-deprecated-builtins \
  -I"$TGCALLS" -I"$OWT" -I"$OWT/third_party/abseil-cpp" \
  "$HERE/SocketPriorityTests.cpp" "$OWT/rtc_base/physical_socket_server.cc" "$LIB" \
  -framework Foundation -framework CoreFoundation -framework AudioToolbox -framework CoreAudio -o "$OUT"
"$OUT"
