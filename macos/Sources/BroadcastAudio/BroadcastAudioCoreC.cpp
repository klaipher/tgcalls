#include "BroadcastAudioCoreBridge.h"
#include "BroadcastSpan.h"

#include <cmath>
#include <vector>

// Unchecked pointer and length use does not build here (BroadcastSpan.h turns a C pair into a span).
#pragma clang diagnostic error "-Wunsafe-buffer-usage"

struct BroadcastAudioCore {
    std::shared_ptr<broadcast_audio::Core> core;
};

std::shared_ptr<broadcast_audio::Core> BroadcastAudioCoreShared(BroadcastAudioCoreRef core) {
    return core->core;
}

BroadcastAudioCoreRef BroadcastAudioCoreCreate(void) {
    auto handle = new BroadcastAudioCore();
    handle->core = std::make_shared<broadcast_audio::Core>();
    return handle;
}

void BroadcastAudioCoreRelease(BroadcastAudioCoreRef core) {
    delete core;
}

double BroadcastAudioCoreNow(BroadcastAudioCoreRef core) {
    return (double)core->core->nowUs() / 1e6;
}

bool BroadcastAudioCoreEnqueueSegment(BroadcastAudioCoreRef core, int64_t timestampMs, const uint32_t *ssrcs, const int16_t *const *samples, const size_t *sampleCounts, const size_t *startSamples, size_t channelCount) {
    using broadcast_audio::spanOf;
    // The C caller's parallel arrays of `channelCount` entries.
    const auto ssrcList = spanOf(ssrcs, channelCount);
    const auto sampleList = spanOf(samples, channelCount);
    const auto countList = spanOf(sampleCounts, channelCount);
    const auto startList = spanOf(startSamples, channelCount);
    std::vector<broadcast_audio::ChannelSamples> channels(channelCount);
    for (size_t i = 0; i < channelCount; i++) {
        channels[i].ssrc = ssrcList[i];
        channels[i].samples = spanOf(sampleList[i], countList[i]);
        channels[i].startSample = startList.empty() ? 0 : startList[i];
    }
    return core->core->enqueueSegment(timestampMs, channels);
}

bool BroadcastAudioCorePlay(BroadcastAudioCoreRef core, int64_t timestampMs, double hostTime, int32_t offsetMs) {
    return core->core->play(timestampMs, (int64_t)std::llround(hostTime * 1e6), offsetMs);
}

void BroadcastAudioCoreSetActive(BroadcastAudioCoreRef core, bool active) {
    core->core->setActive(active);
}

void BroadcastAudioCoreSetVolume(BroadcastAudioCoreRef core, uint32_t ssrc, float volume) {
    core->core->setVolume(ssrc, volume);
}

void BroadcastAudioCoreReset(BroadcastAudioCoreRef core) {
    core->core->reset();
}

size_t BroadcastAudioCoreTakeLevels(BroadcastAudioCoreRef core, BroadcastAudioLevel *levels, size_t capacity) {
    const auto taken = core->core->takeLevels();
    const size_t count = std::min(taken.size(), capacity);
    const auto out = broadcast_audio::spanOf(levels, capacity);
    for (size_t i = 0; i < count; i++) {
        out[i].ssrc = taken[i].ssrc;
        out[i].level = taken[i].level;
        out[i].voice = taken[i].voice;
    }
    return count;
}
