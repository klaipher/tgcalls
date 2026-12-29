#ifndef TGCALLS_GROUP_SPATIAL_AUDIO_H
#define TGCALLS_GROUP_SPATIAL_AUDIO_H

// NANOGRAM: Spatial Voices in group calls. Each remote participant's mono 10 ms frame becomes a stereo frame before
// WebRTC's mixer, with the side taken from where the participant's video tile is. Header only, so that no platform's
// build list gains a source file.
//
// The law is level only and never raises a sample: the ear on the voice's side gets exactly today's sample, the other
// ear a quieter one. So there is no new clipping, a mono downmix has no comb filtering, and the output device's type
// does not matter. Gains ramp over one frame. A one-channel output passes every frame through untouched.
//
// Threads: setLayout from any thread; AddSource / RemoveSource on WebRTC's worker thread; Mix on the audio thread; the
// sources may be pulled in parallel (the macOS playout workers). Mix and the pull allocate nothing.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <utility>
#include <vector>

#include "api/audio/audio_frame.h"
#include "api/audio/audio_mixer.h"
#include "api/audio/builtin_audio_processing_builder.h"
#include "api/audio/echo_canceller3_config.h"
#include "api/make_ref_counted.h"
#include "api/scoped_refptr.h"
#include "modules/audio_mixer/audio_mixer_impl.h"

#include "CallsRuntimeSwitches.h"

namespace tgcalls {
namespace spatial {

// A tile at the left or right edge of the video area is heard this far off centre, never hard in one ear.
constexpr float kMaxAzimuthDegrees = 40.0f;
// The level law: the far ear is quieter by kFarEarDbAt60 * sin(azimuth) / sin(60 degrees) decibels.
constexpr float kFarEarDbAt60 = 9.0f;
// Tiles closer together than this (a single column, one tile) say nothing about sides: fixed seats are used.
constexpr float kMinTileSpreadDegrees = 10.0f;
// The seats used without tiles, in the order they are taken at first speech.
constexpr std::array<float, 7> kSeats = {0.0f, -30.0f, 30.0f, -15.0f, 15.0f, -40.0f, 40.0f};
// -45 dBFS: a frame with a louder peak counts as speech.
constexpr int kSpeechPeak = 184;
// In 10 ms mix ticks: a person counts as speaking this long after their last loud frame ...
constexpr uint64_t kSpeakingTicks = 60;
// ... and as recently active (for choosing a free side) this long.
constexpr uint64_t kRecentTicks = 200;

struct Gains {
    float left = 1.0f;
    float right = 1.0f;
};

// Positive yaw is the listener's head turned left (CoreMotion's sense): the voice is then more to the right of the face.
// The result may leave the range; gainsForAzimuth clamps it. With the width off (0) the head turns nothing.
inline float turnedAzimuth(float azimuth, float listenerYaw) {
    return CallsRuntimeSwitches::spatialVoicesDegrees() == 0 ? 0.0f : azimuth + listenerYaw;
}

// Positive azimuth is to the right.
inline Gains gainsForAzimuth(float azimuth) {
    Gains gains;
    if (!(std::fabs(azimuth) > 0.0f)) {
        return gains;
    }
    constexpr float kRadians = 3.14159265358979f / 180.0f;
    const float degrees = std::min(std::fabs(azimuth), kMaxAzimuthDegrees);
    const float decibels = kFarEarDbAt60 * std::sin(degrees * kRadians) / std::sin(60.0f * kRadians);
    const float farEar = std::pow(10.0f, -decibels / 20.0f);
    if (azimuth > 0.0f) {
        gains.left = farEar;
    } else {
        gains.right = farEar;
    }
    return gains;
}

// Places are kept on the full scale; the person's choice of width narrows all of them alike when a frame is panned.
inline float chosenWidth(float azimuth) {
    return azimuth * static_cast<float>(CallsRuntimeSwitches::spatialVoicesDegrees()) / kMaxAzimuthDegrees;
}

// data holds `samples` mono samples and has room for twice as many; it is left interleaved stereo. Written from the
// end, so no scratch buffer is needed. Gains go linearly from `from` to `to`, reaching `to` at the last sample. Both
// are at most 1, so no output sample is louder than the input sample.
inline void panInPlace(int16_t *data, size_t samples, Gains from, Gains to) {
    const float step = samples != 0 ? 1.0f / static_cast<float>(samples) : 0.0f;
    for (size_t i = samples; i != 0; --i) {
        const float position = static_cast<float>(i) * step;
        const bool last = i == samples;
        const float left = last ? to.left : from.left + (to.left - from.left) * position;
        const float right = last ? to.right : from.right + (to.right - from.right) * position;
        const float sample = static_cast<float>(data[i - 1]);
        data[2 * (i - 1)] = static_cast<int16_t>(std::lrintf(sample * left));
        data[2 * (i - 1) + 1] = static_cast<int16_t>(std::lrintf(sample * right));
    }
}

// One remote voice, shared between its pull (which reports speech and reads the azimuth) and the layout tick.
struct VoiceState {
    explicit VoiceState(uint32_t ssrc_) : ssrc(ssrc_) {}

    const uint32_t ssrc;
    std::atomic<float> azimuth{0.0f};
    std::atomic<bool> heard{false};
    int memory = -1; // the tick's own
};

} // namespace spatial

// Where each voice is. Shared by the call's owner (setLayout) and the engine's mixer (tick).
class SpatialAudioControl {
public:
    // tileCentres: ssrc -> the horizontal centre of that participant's tile in the video area, 0 (left) to 1 (right).
    // Entries that are never heard (the own tile, any unused ssrc such as 0) still count for the spread of the tiles.
    // centred: ssrcs heard in the middle whatever the tiles say (shared screen audio, an enlarged participant).
    // A voice does not move while its person speaks; it takes its new place at their next pause.
    void setLayout(std::map<uint32_t, float> const &tileCentres, std::set<uint32_t> const &centred) {
        Layout layout;
        layout.tiles.reserve(tileCentres.size());
        float lowest = spatial::kMaxAzimuthDegrees;
        float highest = -spatial::kMaxAzimuthDegrees;
        for (auto const &tile : tileCentres) {
            if (!std::isfinite(tile.second)) {
                continue;
            }
            const float azimuth = std::max(-spatial::kMaxAzimuthDegrees, std::min(spatial::kMaxAzimuthDegrees,
                (tile.second - 0.5f) * 2.0f * spatial::kMaxAzimuthDegrees));
            layout.tiles.emplace_back(tile.first, azimuth);
            lowest = std::min(lowest, azimuth);
            highest = std::max(highest, azimuth);
        }
        layout.tilesSpread = highest - lowest >= spatial::kMinTileSpreadDegrees;
        layout.centred.assign(centred.begin(), centred.end());
        {
            std::lock_guard<std::mutex> lock(_mutex);
            std::swap(_layout, layout);
        }
        // `layout` now holds the old vectors and frees them here, outside the lock the audio thread takes.
    }

    // Head turning (see spatial::turnedAzimuth), from any thread. Applied when a frame is panned, not to the stored
    // places: a voice turns with the head also while its person speaks.
    void setListenerYaw(float degrees) {
        _listenerYaw.store(std::isfinite(degrees) ? degrees : 0.0f, std::memory_order_relaxed);
    }

    std::atomic<float> const &listenerYaw() const { return _listenerYaw; }

    // Once per 10 ms mix, on the audio thread. Allocates nothing.
    void tick(std::vector<spatial::VoiceState *> const &voices) {
        std::lock_guard<std::mutex> lock(_mutex);
        const uint64_t now = ++_now;
        for (spatial::VoiceState *voice : voices) {
            Memory &memory = memoryFor(*voice, now);
            if (voice->heard.exchange(false, std::memory_order_relaxed)) {
                memory.lastSpeech = now;
            }
        }
        for (spatial::VoiceState *voice : voices) {
            Memory &memory = memoryFor(*voice, now);
            float target = 0.0f;
            if (targetFor(voice->ssrc, memory, now, target)) {
                const bool speaking = memory.lastSpeech != 0 && now - memory.lastSpeech < spatial::kSpeakingTicks;
                if (!memory.placed || !speaking) {
                    memory.azimuth = target;
                    memory.placed = true;
                }
            }
            voice->azimuth.store(memory.azimuth, std::memory_order_relaxed);
        }
    }

private:
    struct Layout {
        std::vector<std::pair<uint32_t, float>> tiles; // ssrc, azimuth; sorted by ssrc
        std::vector<uint32_t> centred; // sorted
        bool tilesSpread = false;
    };

    // Kept per ssrc for the whole call, so a voice the engine removes and adds again keeps its place.
    struct Memory {
        uint32_t ssrc = 0;
        bool used = false;
        bool placed = false;
        int seat = -1;
        float azimuth = 0.0f;
        uint64_t lastSpeech = 0; // 0: never
        uint64_t lastSeen = 0;
    };

    static constexpr size_t kMemories = 256;

    Memory &memoryFor(spatial::VoiceState &voice, uint64_t now) {
        if (voice.memory >= 0) {
            Memory &cached = _memories[static_cast<size_t>(voice.memory)];
            if (cached.used && cached.ssrc == voice.ssrc) {
                cached.lastSeen = now;
                return cached;
            }
        }
        size_t found = kMemories;
        size_t oldest = 0;
        for (size_t i = 0; i < kMemories; ++i) {
            if (_memories[i].used && _memories[i].ssrc == voice.ssrc) {
                found = i;
                break;
            }
            // Unused entries have lastSeen 0 and are taken first.
            if (_memories[i].lastSeen < _memories[oldest].lastSeen) {
                oldest = i;
            }
        }
        if (found == kMemories) {
            found = oldest;
            _memories[found] = Memory();
            _memories[found].used = true;
            _memories[found].ssrc = voice.ssrc;
        }
        voice.memory = static_cast<int>(found);
        _memories[found].lastSeen = now;
        return _memories[found];
    }

    // False: nothing new to go to, the voice stays where it is.
    bool targetFor(uint32_t ssrc, Memory &memory, uint64_t now, float &target) {
        if (std::binary_search(_layout.centred.begin(), _layout.centred.end(), ssrc)) {
            target = 0.0f;
            return true;
        }
        if (_layout.tilesSpread) {
            const auto tile = std::lower_bound(_layout.tiles.begin(), _layout.tiles.end(), ssrc,
                [](std::pair<uint32_t, float> const &item, uint32_t value) { return item.first < value; });
            if (tile != _layout.tiles.end() && tile->first == ssrc) {
                target = tile->second;
                return true;
            }
            // No tile: a tile that scrolled off keeps its place; a new voice takes the emptiest side when it speaks.
            if (memory.placed || memory.lastSpeech == 0) {
                return false;
            }
            target = farthestSeat(memory, now);
            return true;
        }
        if (memory.seat < 0) {
            if (memory.lastSpeech == 0) {
                return false;
            }
            memory.seat = takeSeat();
        }
        target = spatial::kSeats[static_cast<size_t>(memory.seat)];
        return true;
    }

    // The first seat nobody holds; with all held, the one whose holders spoke longest ago.
    int takeSeat() const {
        std::array<uint64_t, spatial::kSeats.size()> heard = {};
        for (Memory const &memory : _memories) {
            if (memory.used && memory.seat >= 0) {
                uint64_t &last = heard[static_cast<size_t>(memory.seat)];
                last = std::max(last, memory.lastSpeech);
            }
        }
        // A seat is only taken at first speech, so an unheld one has 0.
        return static_cast<int>(std::min_element(heard.begin(), heard.end()) - heard.begin());
    }

    float farthestSeat(Memory const &self, uint64_t now) const {
        std::array<float, spatial::kSeats.size()> distance;
        distance.fill(1000.0f);
        for (Memory const &memory : _memories) {
            if (&memory == &self || !memory.used || !memory.placed || memory.lastSpeech == 0 || now - memory.lastSpeech >= spatial::kRecentTicks) {
                continue;
            }
            for (size_t seat = 0; seat < spatial::kSeats.size(); ++seat) {
                distance[seat] = std::min(distance[seat], std::fabs(spatial::kSeats[seat] - memory.azimuth));
            }
        }
        return spatial::kSeats[static_cast<size_t>(std::max_element(distance.begin(), distance.end()) - distance.begin())];
    }

    std::atomic<float> _listenerYaw{0.0f};
    std::mutex _mutex;
    Layout _layout;
    std::array<Memory, kMemories> _memories = {};
    uint64_t _now = 0;
};

// For an engine with Spatial Voices whose processing module is WebRTC's own (the macOS software echo canceller, AEC3).
// AEC3 otherwise works in mono until it has heard the channels differ for a while, and cancels much less echo for a few
// seconds when the first voice off centre makes it switch. With the detection off it is multichannel from the first
// frame. Both configs are passed, because AEC3 requires them to agree and would use a single one for both.
inline void keepEchoCancellerMultichannel(webrtc::BuiltinAudioProcessingBuilder &builder) {
    webrtc::EchoCanceller3Config mono;
    mono.multi_channel.detect_stereo_content = false;
    webrtc::EchoCanceller3Config multichannel = webrtc::EchoCanceller3Config::CreateDefaultMultichannelConfig();
    multichannel.multi_channel.detect_stereo_content = false;
    builder.SetEchoCancellerConfig(mono, multichannel);
}

// The mixer the engine gives WebRTC: every source is wrapped in a panning one and mixed by `inner` (WebRTC's mixer,
// or the macOS sandbox mixer), whose order of work and limiter stay as they are.
class SpatialAudioMixer : public webrtc::AudioMixer {
public:
    SpatialAudioMixer(webrtc::scoped_refptr<webrtc::AudioMixer> inner, std::shared_ptr<SpatialAudioControl> control) :
    _control(std::move(control)),
    _inner(std::move(inner)) {
        _voices.reserve(64);
        _states.reserve(64);
    }

    bool AddSource(Source *source) override {
        if (!source) {
            return false;
        }
        auto voice = std::make_unique<Voice>(source, _channels, _control->listenerYaw());
        Voice *raw = voice.get();
        {
            std::lock_guard<std::mutex> lock(_mutex);
            if (find(source) != _voices.end()) {
                return false;
            }
            _states.push_back(&raw->state);
            _voices.push_back(std::move(voice));
        }
        if (_inner->AddSource(raw)) {
            return true;
        }
        take(source);
        return false;
    }

    // The inner mixer first: once it returns, it no longer pulls the wrapper. Then the list, then the wrapper is
    // destroyed outside the lock.
    void RemoveSource(Source *source) override {
        Voice *raw = nullptr;
        {
            std::lock_guard<std::mutex> lock(_mutex);
            const auto item = find(source);
            if (item == _voices.end()) {
                return;
            }
            raw = item->get();
        }
        _inner->RemoveSource(raw);
        take(source);
    }

    void Mix(size_t channels, webrtc::AudioFrame *output) override {
        // Before the inner mix: its pulls read this, on the macOS playout workers from other threads.
        _channels.store(channels, std::memory_order_release);
        {
            std::lock_guard<std::mutex> lock(_mutex);
            _control->tick(_states);
        }
        _inner->Mix(channels, output);
    }

protected:
    ~SpatialAudioMixer() override = default;

private:
    class Voice final : public Source {
    public:
        Voice(Source *source_, std::atomic<size_t> const &channels, std::atomic<float> const &listenerYaw) :
        source(source_),
        state(static_cast<uint32_t>(source_->Ssrc())),
        _channels(channels),
        _listenerYaw(listenerYaw) {}

        AudioFrameInfo GetAudioFrameWithInfo(int sampleRate, webrtc::AudioFrame *frame) override {
            const AudioFrameInfo info = source->GetAudioFrameWithInfo(sampleRate, frame);
            if (info != AudioFrameInfo::kNormal || frame->muted() || frame->num_channels() != 1) {
                return info;
            }
            const size_t samples = frame->samples_per_channel();
            const int16_t *input = frame->data();
            for (size_t i = 0; i < samples; ++i) {
                if (input[i] > spatial::kSpeechPeak || input[i] < -spatial::kSpeechPeak) {
                    state.heard.store(true, std::memory_order_relaxed);
                    break;
                }
            }
            if (_channels.load(std::memory_order_acquire) < 2 || samples * 2 > frame->max_16bit_samples()) {
                // Untouched. A later stereo output ramps from the centre.
                _applied = spatial::Gains();
                _hasApplied = true;
                return info;
            }
            const float azimuth = spatial::chosenWidth(state.azimuth.load(std::memory_order_relaxed));
            const spatial::Gains target = spatial::gainsForAzimuth(spatial::turnedAzimuth(azimuth, _listenerYaw.load(std::memory_order_relaxed)));
            const spatial::Gains from = _hasApplied ? _applied : target;
            frame->SetLayoutAndNumChannels(webrtc::CHANNEL_LAYOUT_STEREO, 2);
            spatial::panInPlace(frame->mutable_data(), samples, from, target);
            _applied = target;
            _hasApplied = true;
            return info;
        }

        int Ssrc() const override { return source->Ssrc(); }
        int PreferredSampleRate() const override { return source->PreferredSampleRate(); }

        Source *const source;
        spatial::VoiceState state;

    private:
        std::atomic<size_t> const &_channels;
        std::atomic<float> const &_listenerYaw;
        spatial::Gains _applied;
        bool _hasApplied = false;
    };

    std::vector<std::unique_ptr<Voice>>::iterator find(Source *source) {
        return std::find_if(_voices.begin(), _voices.end(), [source](std::unique_ptr<Voice> const &voice) {
            return voice->source == source;
        });
    }

    void take(Source *source) {
        std::unique_ptr<Voice> removed;
        std::lock_guard<std::mutex> lock(_mutex);
        const auto item = find(source);
        if (item == _voices.end()) {
            return;
        }
        _states.erase(std::remove(_states.begin(), _states.end(), &(*item)->state), _states.end());
        removed = std::move(*item);
        _voices.erase(item);
        // `lock` is destroyed before `removed` (reverse order of declaration): the wrapper is freed unlocked.
    }

    const std::shared_ptr<SpatialAudioControl> _control;
    std::atomic<size_t> _channels{1};
    std::mutex _mutex;
    std::vector<std::unique_ptr<Voice>> _voices;
    std::vector<spatial::VoiceState *> _states; // one per voice, for the tick
    // Declared after the voices: destroyed before them.
    const webrtc::scoped_refptr<webrtc::AudioMixer> _inner;
};

// inner: the mixer the engine would have used, or null for WebRTC's own.
inline webrtc::scoped_refptr<webrtc::AudioMixer> makeSpatialMixer(
    webrtc::scoped_refptr<webrtc::AudioMixer> inner,
    std::shared_ptr<SpatialAudioControl> control
) {
    if (!inner) {
        inner = webrtc::AudioMixerImpl::Create();
    }
    return webrtc::make_ref_counted<SpatialAudioMixer>(std::move(inner), std::move(control));
}

} // namespace tgcalls

#endif
