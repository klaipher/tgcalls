#ifndef BROADCAST_AUDIO_CORE_BRIDGE_H
#define BROADCAST_AUDIO_CORE_BRIDGE_H

#include "BroadcastAudioCore.h"
#include <TgVoipWebrtc/BroadcastAudioCoreC.h>

#include <memory>

#pragma clang diagnostic push
#pragma clang diagnostic error "-Wunsafe-buffer-usage"

// C++ only: the core behind a C handle, for building playout observers (the iOS adapter, the testbench runner).
std::shared_ptr<broadcast_audio::Core> BroadcastAudioCoreShared(BroadcastAudioCoreRef _Nonnull core);

#pragma clang diagnostic pop

#endif
