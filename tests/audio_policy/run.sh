#!/bin/sh
set -e
# Every warning is an error; an implementation may leave a parameter of its interface unused. Library headers are system headers.
HERE="$(cd "$(dirname "$0")" && pwd)"
TGCALLS="$HERE/../../tgcalls"
OWT="${TG_OWT:-$HERE/../../../webrtc}"
LIB="${TG_OWT_LIB:-$HERE/../../../../core-xprojects/webrtc/build/arm64/libtg_owt.a}"
OUT="${TMPDIR:-/tmp}/tgcalls-audio-policy-tests"
xcrun clang++ -std=c++20 -O1 -DWEBRTC_MAC -DWEBRTC_POSIX -DNDEBUG -Wall -Wextra -Werror -Wno-unused-parameter \
  -I"$TGCALLS" -isystem "$OWT" -isystem "$OWT/third_party/abseil-cpp" \
  "$HERE/AudioPolicyTests.cpp" "$LIB" \
  -framework Foundation -framework CoreFoundation -framework AudioToolbox -framework CoreAudio -o "$OUT"
"$OUT"
