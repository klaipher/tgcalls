// Spatial Voices (tgcalls/group/GroupSpatialAudio.h): the level law, the layout rules, the mixer wrapper around WebRTC's
// own mixer, removal while mixing, parallel pulls, and no allocation on the audio thread. No device, nothing is played.
// Run: run.sh (SANITIZE=address or SANITIZE=thread for the sanitizers).

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <random>
#include <thread>
#include <vector>

#include "group/GroupSpatialAudio.h"

using tgcalls::SpatialAudioControl;
namespace spatial = tgcalls::spatial;

namespace {

int gFailures = 0;

#define CHECK(condition) do { if (!(condition)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition); gFailures++; } } while (0)

constexpr int kRate = 48000;
constexpr size_t kSamples = kRate / 100;

struct FakeSource : webrtc::AudioMixer::Source {
    FakeSource(int ssrc_, int amplitude_) : ssrc(ssrc_), amplitude(amplitude_) {
        for (size_t i = 0; i < kSamples; ++i) {
            data[i] = static_cast<int16_t>(std::lrint(amplitude_ * std::sin(2.0 * M_PI * (i * (ssrc_ % 7 + 1)) / kSamples)));
        }
    }

    AudioFrameInfo GetAudioFrameWithInfo(int sampleRate, webrtc::AudioFrame *frame) override {
        ++pulls;
        frame->UpdateFrame(0, data.data(), kSamples, sampleRate, webrtc::AudioFrame::kNormalSpeech, webrtc::AudioFrame::kVadActive, channels);
        return info;
    }
    int Ssrc() const override { return ssrc; }
    int PreferredSampleRate() const override { return kRate; }

    int ssrc;
    int amplitude;
    size_t channels = 1;
    AudioFrameInfo info = AudioFrameInfo::kNormal;
    std::atomic<int> pulls{0};
    std::array<int16_t, kSamples * 2> data = {};
};

// The least an inner mixer can do, allocating nothing in Mix: pulls every source (optionally from two threads, as the
// macOS playout workers do) and keeps each one's last frame.
class RecordingMixer : public webrtc::AudioMixer {
public:
    struct Slot {
        Source *source = nullptr;
        webrtc::AudioFrame frame;
        Source::AudioFrameInfo info = Source::AudioFrameInfo::kMuted;
    };

    explicit RecordingMixer(bool parallel_ = false) : parallel(parallel_) {}

    bool AddSource(Source *source) override {
        std::lock_guard<std::mutex> lock(mutex);
        for (auto &slot : slots) {
            if (!slot.source) {
                slot.source = source;
                return true;
            }
        }
        return false;
    }
    void RemoveSource(Source *source) override {
        std::lock_guard<std::mutex> lock(mutex);
        for (auto &slot : slots) {
            if (slot.source == source) {
                slot.source = nullptr;
            }
        }
    }
    void Mix(size_t, webrtc::AudioFrame *) override {
        std::lock_guard<std::mutex> lock(mutex);
        const auto pull = [this](size_t first) {
            for (size_t i = first; i < slots.size(); i += parallel ? 2 : 1) {
                if (slots[i].source) {
                    slots[i].info = slots[i].source->GetAudioFrameWithInfo(kRate, &slots[i].frame);
                }
            }
        };
        if (parallel) {
            std::thread other(pull, 1);
            pull(0);
            other.join();
        } else {
            pull(0);
        }
    }
    // The wrapper's last frame for the source with this ssrc.
    const webrtc::AudioFrame *frame(int ssrc) {
        for (auto &slot : slots) {
            if (slot.source && slot.source->Ssrc() == ssrc) {
                return &slot.frame;
            }
        }
        return nullptr;
    }

    bool parallel;
    std::mutex mutex;
    std::array<Slot, 16> slots;
};

// ---------------------------------------------------------------------------------------------------------- the law

void testGains() {
    const auto centre = spatial::gainsForAzimuth(0.0f);
    CHECK(centre.left == 1.0f && centre.right == 1.0f);
    float previous = 1.0f;
    for (float azimuth = 5.0f; azimuth <= 40.0f; azimuth += 5.0f) {
        const auto right = spatial::gainsForAzimuth(azimuth);
        const auto left = spatial::gainsForAzimuth(-azimuth);
        CHECK(right.right == 1.0f && right.left < previous && right.left > 0.0f);
        CHECK(left.left == 1.0f && left.right == right.left);
        previous = right.left;
    }
    CHECK(spatial::gainsForAzimuth(90.0f).left == spatial::gainsForAzimuth(40.0f).left);
    // Energy against today's L = R = x, at the strengths the owner listens to.
    for (float azimuth : {20.0f, 30.0f, 40.0f}) {
        const float far = spatial::gainsForAzimuth(azimuth).left;
        const double total = 10.0 * std::log10((1.0 + double(far) * far) / 2.0);
        std::printf("     azimuth %2.0f: far ear %.1f dB, voice %.1f dB in total\n", azimuth, 20.0 * std::log10(far), total);
        CHECK(total < 0.0 && total > -2.4);
    }
}

void testNoSampleRaised() {
    std::mt19937 random(7);
    std::uniform_int_distribution<int> sample(-32768, 32767);
    std::uniform_real_distribution<float> azimuth(-40.0f, 40.0f);
    for (int round = 0; round < 2000; ++round) {
        std::array<int16_t, kSamples * 2> data = {};
        std::array<int16_t, kSamples> input = {};
        for (size_t i = 0; i < kSamples; ++i) {
            input[i] = data[i] = static_cast<int16_t>(round == 0 ? -32768 : (round == 1 ? 32767 : sample(random)));
        }
        const auto from = spatial::gainsForAzimuth(azimuth(random));
        const float to = azimuth(random);
        const auto target = spatial::gainsForAzimuth(to);
        spatial::panInPlace(data.data(), kSamples, round < 2 ? target : from, target);
        bool raised = false;
        bool nearChanged = false;
        for (size_t i = 0; i < kSamples; ++i) {
            raised = raised || std::abs(int(data[2 * i])) > std::abs(int(input[i])) || std::abs(int(data[2 * i + 1])) > std::abs(int(input[i]));
            if (round < 2) {
                nearChanged = nearChanged || data[2 * i + (to > 0.0f ? 1 : 0)] != input[i];
            }
        }
        CHECK(!raised);
        CHECK(!nearChanged);
    }
}

// A constant input while the voice jumps from one side to the other: the output moves in steps of at most one sample's
// share of the gain change, and the next frame carries on where this one ended.
void testRamp() {
    constexpr int kLevel = 30000;
    const auto left = spatial::gainsForAzimuth(-40.0f);
    const auto right = spatial::gainsForAzimuth(40.0f);
    std::array<int16_t, kSamples * 2> first = {};
    std::array<int16_t, kSamples * 2> second = {};
    for (size_t i = 0; i < kSamples; ++i) {
        first[i] = second[i] = kLevel;
    }
    spatial::panInPlace(first.data(), kSamples, left, right);
    spatial::panInPlace(second.data(), kSamples, right, right);
    const int limit = static_cast<int>(kLevel * (1.0f - right.left) / kSamples) + 2;
    int largest = 0;
    for (int channel = 0; channel < 2; ++channel) {
        int previous = static_cast<int>(std::lrintf(kLevel * (channel == 0 ? left.left : left.right)));
        for (const auto *frame : {&first, &second}) {
            for (size_t i = 0; i < kSamples; ++i) {
                const int value = (*frame)[2 * i + channel];
                largest = std::max(largest, std::abs(value - previous));
                previous = value;
            }
        }
    }
    std::printf("     ramp: largest step %d of %d (limit %d)\n", largest, kLevel, limit);
    CHECK(largest <= limit);
    CHECK(second[1] == kLevel);
}

// ---------------------------------------------------------------------------------------------- the mixer wrapper

webrtc::scoped_refptr<webrtc::AudioMixer> spatialMixer(std::shared_ptr<SpatialAudioControl> control) {
    return tgcalls::makeSpatialMixer(nullptr, std::move(control));
}

// One-channel output whatever the layout, and stereo output with every voice in the middle, are bit for bit what
// WebRTC's mixer gives today.
void testUnchanged() {
    for (size_t channels : {size_t(1), size_t(2)}) {
        for (int voices : {1, 3}) {
            auto control = std::make_shared<SpatialAudioControl>();
            control->setLayout({{1, 0.0f}, {2, 1.0f}, {3, 0.5f}}, channels == 2 ? std::set<uint32_t>{1, 2, 3} : std::set<uint32_t>{});
            auto plain = webrtc::AudioMixerImpl::Create();
            auto panned = spatialMixer(control);
            std::vector<std::unique_ptr<FakeSource>> a, b;
            for (int i = 1; i <= voices; ++i) {
                a.push_back(std::make_unique<FakeSource>(i, 20000));
                b.push_back(std::make_unique<FakeSource>(i, 20000));
                CHECK(plain->AddSource(a.back().get()));
                CHECK(panned->AddSource(b.back().get()));
            }
            webrtc::AudioFrame expected, actual;
            for (int tick = 0; tick < 20; ++tick) {
                plain->Mix(channels, &expected);
                panned->Mix(channels, &actual);
                CHECK(actual.num_channels() == expected.num_channels() && actual.samples_per_channel() == expected.samples_per_channel());
                const size_t count = expected.samples_per_channel() * expected.num_channels();
                CHECK(std::memcmp(actual.data(), expected.data(), count * sizeof(int16_t)) == 0);
            }
            for (int i = 0; i < voices; ++i) {
                plain->RemoveSource(a[i].get());
                panned->RemoveSource(b[i].get());
            }
        }
    }
}

// A tile on the left: the left channel is exactly today's, the right one quieter. A muted and a stereo source pass.
void testSides() {
    auto control = std::make_shared<SpatialAudioControl>();
    control->setLayout({{1, 0.0f}, {99, 1.0f}}, {});
    auto inner = webrtc::make_ref_counted<RecordingMixer>();
    auto mixer = tgcalls::makeSpatialMixer(inner, control);
    FakeSource voice(1, 10000), muted(2, 10000), music(3, 10000);
    muted.info = webrtc::AudioMixer::Source::AudioFrameInfo::kMuted;
    music.channels = 2;
    mixer->AddSource(&voice);
    mixer->AddSource(&muted);
    mixer->AddSource(&music);
    webrtc::AudioFrame output;
    mixer->Mix(2, &output);
    mixer->Mix(2, &output);
    const auto *frame = inner->frame(1);
    CHECK(frame && frame->num_channels() == 2 && frame->channel_layout() == webrtc::CHANNEL_LAYOUT_STEREO);
    const float far = spatial::gainsForAzimuth(-40.0f).right;
    bool near = true, farSide = true;
    for (size_t i = 0; i < kSamples; ++i) {
        near = near && frame->data()[2 * i] == voice.data[i];
        farSide = farSide && frame->data()[2 * i + 1] == static_cast<int16_t>(std::lrintf(voice.data[i] * far));
    }
    CHECK(near);
    CHECK(farSide);
    CHECK(inner->frame(2)->num_channels() == 1);
    CHECK(std::memcmp(inner->frame(3)->data(), music.data.data(), kSamples * 2 * sizeof(int16_t)) == 0);
    // A narrower choice is heard in the next frame but one (one ramps); 0 is the centre.
    for (int degrees : {20, 30, 0, 40}) {
        tgcalls::CallsRuntimeSwitches::setSpatialVoicesDegrees(degrees);
        mixer->Mix(2, &output);
        mixer->Mix(2, &output);
        const float chosen = spatial::gainsForAzimuth(-static_cast<float>(degrees)).right;
        bool matches = true;
        for (size_t i = 0; i < kSamples; ++i) {
            matches = matches && inner->frame(1)->data()[2 * i] == voice.data[i]
                && std::abs(inner->frame(1)->data()[2 * i + 1] - voice.data[i] * chosen) <= 1.0f;
        }
        CHECK(matches);
    }
    // Mono output: untouched. Back to stereo: from the centre, not from where it was.
    mixer->Mix(1, &output);
    CHECK(inner->frame(1)->num_channels() == 1);
    CHECK(std::memcmp(inner->frame(1)->data(), voice.data.data(), kSamples * sizeof(int16_t)) == 0);
    mixer->Mix(2, &output);
    CHECK(inner->frame(1)->num_channels() == 2);
    CHECK(std::abs(inner->frame(1)->data()[2 * 11 + 1]) > std::lrintf(std::abs(voice.data[11]) * far));
    mixer->RemoveSource(&voice);
    mixer->RemoveSource(&muted);
    mixer->RemoveSource(&music);
}

// ------------------------------------------------------------------------------------------------- the layout rules

void testHeadYaw() {
    bool same = true;
    for (float azimuth = -40.0f; azimuth <= 40.0f; azimuth += 1.0f) {
        const spatial::Gains plain = spatial::gainsForAzimuth(azimuth);
        const spatial::Gains still = spatial::gainsForAzimuth(spatial::turnedAzimuth(azimuth, 0.0f));
        same = same && plain.left == still.left && plain.right == still.right;
    }
    CHECK(same);
    // Head turned left: the voice ahead is now on the right, so the left ear is the quieter one.
    const spatial::Gains left = spatial::gainsForAzimuth(spatial::turnedAzimuth(0.0f, 20.0f));
    CHECK(left.left < 1.0f && left.right == 1.0f);
    CHECK(spatial::gainsForAzimuth(spatial::turnedAzimuth(30.0f, 90.0f)).left == spatial::gainsForAzimuth(40.0f).left);
    CHECK(spatial::gainsForAzimuth(spatial::turnedAzimuth(20.0f, -20.0f)).right == 1.0f);
    CHECK(spatial::gainsForAzimuth(spatial::turnedAzimuth(20.0f, -20.0f)).left == 1.0f);
    tgcalls::CallsRuntimeSwitches::setSpatialVoicesDegrees(0);
    CHECK(spatial::turnedAzimuth(0.0f, 20.0f) == 0.0f);
    tgcalls::CallsRuntimeSwitches::setSpatialVoicesDegrees(40);
}

struct Room {
    std::shared_ptr<SpatialAudioControl> control = std::make_shared<SpatialAudioControl>();
    std::vector<std::unique_ptr<spatial::VoiceState>> states;

    spatial::VoiceState *add(uint32_t ssrc) {
        states.push_back(std::make_unique<spatial::VoiceState>(ssrc));
        return states.back().get();
    }
    void run(int ticks, std::vector<spatial::VoiceState *> const &speaking = {}) {
        std::vector<spatial::VoiceState *> all;
        for (auto &state : states) {
            all.push_back(state.get());
        }
        for (int i = 0; i < ticks; ++i) {
            for (auto *state : speaking) {
                state->heard.store(true);
            }
            control->tick(all);
        }
    }
};

float azimuthOf(spatial::VoiceState *state) { return state->azimuth.load(); }
bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }

void testTiles() {
    Room room;
    room.control->setLayout({{1, 0.25f}, {2, 0.75f}}, {});
    auto *a = room.add(1);
    auto *b = room.add(2);
    room.run(1);
    CHECK(near(azimuthOf(a), -20.0f) && near(azimuthOf(b), 20.0f));
    room.run(100, {a});
    // The tiles swap while `a` speaks: `a` stays, the silent `b` moves at once.
    room.control->setLayout({{1, 0.75f}, {2, 0.25f}}, {});
    room.run(1000, {a});
    CHECK(near(azimuthOf(a), -20.0f) && near(azimuthOf(b), -20.0f));
    room.run(int(spatial::kSpeakingTicks) - 5);
    CHECK(near(azimuthOf(a), -20.0f));
    room.run(10);
    CHECK(near(azimuthOf(a), 20.0f));
    // Shared screen audio and an enlarged participant are in the middle.
    room.control->setLayout({{1, 0.75f}, {2, 0.25f}}, {2});
    room.run(1);
    CHECK(near(azimuthOf(b), 0.0f));
    // A tile that scrolls off keeps its place; a tile outside 0..1 is limited to 40 degrees; NaN is ignored.
    room.control->setLayout({{2, 1.0f}, {5, -3.0f}, {6, std::nanf("")}}, {});
    room.run(100);
    CHECK(near(azimuthOf(a), 20.0f) && near(azimuthOf(b), 40.0f));
    auto *edge = room.add(5);
    auto *nan = room.add(6);
    room.run(1);
    CHECK(near(azimuthOf(edge), -40.0f) && near(azimuthOf(nan), 0.0f));
    // No tile, first words: the side farthest from whoever is talking.
    room.run(int(spatial::kRecentTicks) + 10);
    auto *late = room.add(9);
    room.run(5, {edge});
    CHECK(near(azimuthOf(late), 0.0f));
    room.run(3, {edge, late});
    CHECK(near(azimuthOf(late), 40.0f));
}

void testSeats() {
    Room room;
    // A single column: no sides to take from the tiles.
    room.control->setLayout({{1, 0.5f}, {2, 0.52f}, {3, 0.5f}}, {});
    std::vector<spatial::VoiceState *> people;
    for (uint32_t ssrc = 1; ssrc <= 9; ++ssrc) {
        people.push_back(room.add(ssrc));
    }
    room.run(10);
    for (auto *person : people) {
        CHECK(near(azimuthOf(person), 0.0f));
    }
    // Seats are taken in order of first speech: 3, 1, 2, ...
    const std::vector<size_t> order = {2, 0, 1, 3, 4, 5, 6};
    for (size_t i = 0; i < order.size(); ++i) {
        room.run(5, {people[order[i]]});
        CHECK(near(azimuthOf(people[order[i]]), spatial::kSeats[i]));
        room.run(300);
    }
    for (size_t i = 0; i < order.size(); ++i) {
        CHECK(near(azimuthOf(people[order[i]]), spatial::kSeats[i]));
    }
    // Seats full: the eighth takes the one heard longest ago (the first speaker's).
    room.run(5, {people[7]});
    CHECK(near(azimuthOf(people[7]), spatial::kSeats[0]));
    room.run(300);
    // Removed and added again (the engine's channel eviction): the same place.
    room.states.erase(room.states.begin() + 1);
    room.run(50);
    auto *again = room.add(2);
    room.run(1);
    CHECK(near(azimuthOf(again), spatial::kSeats[2]));
    // Far more ssrcs than the memory holds: nothing breaks, the newest still gets a place.
    for (uint32_t ssrc = 1000; ssrc < 1600; ++ssrc) {
        auto *visitor = room.add(ssrc);
        room.run(2, {visitor});
        room.states.pop_back();
    }
}

// ------------------------------------------------------------------------------------------------------- threading

// Audio thread mixing, the app changing the layout, the engine adding and removing voices, all at once. Each source is
// destroyed right after RemoveSource returns, so a pull after removal is a use after free (SANITIZE=address).
void testThreads(bool parallel) {
    auto control = std::make_shared<SpatialAudioControl>();
    auto mixer = tgcalls::makeSpatialMixer(parallel ? webrtc::scoped_refptr<webrtc::AudioMixer>(webrtc::make_ref_counted<RecordingMixer>(true)) : nullptr, control);
    std::atomic<bool> stop{false};
    std::atomic<int> mixes{0};
    std::thread audio([&] {
        webrtc::AudioFrame output;
        size_t channels = 2;
        while (!stop.load()) {
            mixer->Mix(channels, &output);
            if (++mixes % 50 == 0) {
                channels = 3 - channels;
            }
        }
    });
    std::thread app([&] {
        std::mt19937 random(1);
        std::uniform_real_distribution<float> x(0.0f, 1.0f);
        while (!stop.load()) {
            control->setLayout({{1, x(random)}, {2, x(random)}, {3, x(random)}, {4, x(random)}}, {uint32_t(random() % 6)});
            std::this_thread::yield();
        }
    });
    std::vector<std::unique_ptr<FakeSource>> live(5);
    std::mt19937 random(2);
    const int rounds = parallel ? 300 : 1500;
    for (int i = 0; i < rounds; ++i) {
        auto &source = live[random() % live.size()];
        if (source) {
            mixer->RemoveSource(source.get());
            source.reset();
        } else {
            const int ssrc = int(&source - live.data()) + 1;
            source = std::make_unique<FakeSource>(ssrc, 8000);
            CHECK(mixer->AddSource(source.get()));
        }
        const int seen = mixes.load();
        while (i % 7 == 0 && mixes.load() == seen) {
            std::this_thread::yield();
        }
    }
    for (auto &source : live) {
        if (source) {
            mixer->RemoveSource(source.get());
            source.reset();
        }
    }
    stop.store(true);
    audio.join();
    app.join();
    std::printf("     %s pulls: %d mixes against %d adds and removes\n", parallel ? "parallel" : "WebRTC mixer", mixes.load(), rounds);
}

} // namespace

// ------------------------------------------------------------------------------------------------------ allocations

#if !defined(__SANITIZE_ADDRESS__) && !__has_feature(address_sanitizer) && !__has_feature(thread_sanitizer)
#define COUNT_ALLOCATIONS 1
#endif

#if COUNT_ALLOCATIONS
#include <pthread.h>

extern "C" void (*malloc_logger)(uint32_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t);

namespace {
std::atomic<int> gAllocations{0};
pthread_t gWatched;
void countAllocation(uint32_t type, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t) {
    if ((type & 2) != 0 && pthread_equal(pthread_self(), gWatched)) { // MALLOC_LOG_TYPE_ALLOCATE
        gAllocations++;
    }
}

// The tick and the pulls (the inner mixer here allocates nothing itself).
void testNoAllocation() {
    auto control = std::make_shared<SpatialAudioControl>();
    control->setLayout({{1, 0.0f}, {2, 1.0f}}, {3});
    auto inner = webrtc::make_ref_counted<RecordingMixer>();
    auto mixer = tgcalls::makeSpatialMixer(inner, control);
    std::vector<std::unique_ptr<FakeSource>> sources;
    for (int i = 1; i <= 8; ++i) {
        sources.push_back(std::make_unique<FakeSource>(i, 12000));
        mixer->AddSource(sources.back().get());
    }
    auto output = std::make_unique<webrtc::AudioFrame>();
    gWatched = pthread_self();
    malloc_logger = countAllocation;
    void *volatile probe = std::malloc(32);
    std::free(probe);
    const int probed = gAllocations.exchange(0);
    for (int i = 0; i < 500; ++i) {
        mixer->Mix(i < 400 ? 2 : 1, output.get());
    }
    malloc_logger = nullptr;
    std::printf("     allocations in 500 mixes of 8 voices: %d (the probe counted %d)\n", gAllocations.load(), probed);
    CHECK(probed == 1);
    CHECK(gAllocations.load() == 0);
    for (auto &source : sources) {
        mixer->RemoveSource(source.get());
    }
}
} // namespace
#endif

int main() {
    CHECK(tgcalls::CallsRuntimeSwitches::spatialVoicesDegrees() == 0);
    tgcalls::CallsRuntimeSwitches::setSpatialVoicesDegrees(40);
    testGains();
    testNoSampleRaised();
    testRamp();
    testUnchanged();
    testSides();
    testHeadYaw();
    testTiles();
    testSeats();
    testThreads(false);
    testThreads(true);
#if COUNT_ALLOCATIONS
    testNoAllocation();
#else
    std::printf("     allocation count skipped under a sanitizer\n");
#endif
    std::printf("%s\n", gFailures == 0 ? "PASS" : "FAILED");
    return gFailures == 0 ? 0 : 1;
}
