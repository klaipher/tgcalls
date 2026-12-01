// Host-test stand-in for WebRTC M159's builtin_audio_processing_builder.h: Build() hands out the pass-through APM of
// stub/modules/audio_processing/include/audio_processing.h. Never used in an app build.
#pragma once
#include <memory>

#include "api/environment/environment_factory.h"
#include "modules/audio_processing/include/audio_processing.h"

namespace webrtc {

class BuiltinAudioProcessingBuilder {
public:
    std::unique_ptr<AudioProcessing> Build(const Environment &) { return std::make_unique<AudioProcessing>(); }
};

}  // namespace webrtc
