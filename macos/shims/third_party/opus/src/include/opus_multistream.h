// Nanogram (macOS): WebRTC's modules/audio_coding/codecs/opus/opus_inst.h includes libopus by its Chromium path. The
// Mac's libopus headers are SharedHeaders/libopus/include/opus/ (scripts/configure_frameworks.sh); Package.swift puts
// macos/shims on the header search path for GroupOpusDred.cpp (TGCALLS_ENABLE_OPUS_DRED).
#pragma once
#include <opus/opus_multistream.h>
