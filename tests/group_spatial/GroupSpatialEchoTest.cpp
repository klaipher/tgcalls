// What panned voices do to the software echo canceller (macOS), through this fork's AudioProcessing with a simulated
// linear room: keepEchoCancellerMultichannel (GroupSpatialAudio.h) against WebRTC's default. One voice in the middle
// for 20 s, then the first voices off centre. With the default the canceller switches from mono to multichannel there
// and lets echo through for a moment; with the detection off it is multichannel from the start and must not.
// Synthetic voices, no device, nothing is played. A real room and speaker still need an ear.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>

#include "api/audio/audio_processing.h"
#include "api/environment/environment_factory.h"
#include "group/GroupSpatialAudio.h"

namespace {

constexpr int kRate = 32000;
constexpr int kFrame = kRate / 100;
constexpr int kSeconds = 40;
constexpr int kSwitch = 20;
constexpr int kTail = 1600; // 50 ms of room

// Noise through a moving resonance with syllable-like bursts.
std::vector<float> voice(uint32_t seed) {
    std::mt19937 random(seed);
    std::normal_distribution<float> noise;
    std::uniform_real_distribution<float> uniform(0.0f, 1.0f);
    std::vector<float> samples(kRate * kSeconds);
    float y1 = 0.0f, y2 = 0.0f, envelope = 0.0f, target = 0.0f, frequency = 500.0f;
    for (size_t i = 0; i < samples.size(); ++i) {
        if (i % (kRate / 8) == 0) {
            target = uniform(random) < 0.75f ? 0.4f + uniform(random) : 0.02f;
            frequency = 250.0f + 1800.0f * uniform(random);
        }
        envelope += (target - envelope) * 0.002f;
        const float r = 0.97f;
        const float y = 2.0f * r * std::cos(2.0f * float(M_PI) * frequency / kRate) * y1 - r * r * y2 + noise(random);
        y2 = y1;
        y1 = y;
        samples[i] = envelope * y * 600.0f;
    }
    return samples;
}

// Echo reduction in dB, per second.
std::vector<double> run(bool keepMultichannel, std::vector<float> const (&voices)[3]) {
    webrtc::BuiltinAudioProcessingBuilder builder;
    if (keepMultichannel) {
        tgcalls::keepEchoCancellerMultichannel(builder);
    }
    webrtc::AudioProcessing::Config config;
    config.echo_canceller.enabled = true;
    config.pipeline.multi_channel_render = true;
    builder.SetConfig(config);
    auto apm = builder.Build(webrtc::CreateEnvironment());

    std::mt19937 random(5);
    std::normal_distribution<float> noise;
    std::vector<float> impulse[2];
    for (auto &h : impulse) {
        h.resize(kTail);
        for (int i = 0; i < kTail; ++i) {
            h[i] = noise(random) * std::exp(-i / 300.0f) * 0.05f;
        }
    }
    std::vector<int16_t> history[2];
    const webrtc::StreamConfig renderConfig(kRate, 2);
    const webrtc::StreamConfig captureConfig(kRate, 1);
    std::vector<int16_t> render(kFrame * 2), capture(kFrame), output(kFrame);
    std::vector<double> in(kSeconds, 0.0), out(kSeconds, 0.0);
    size_t position = 0;
    for (int frame = 0; frame < kSeconds * 100; ++frame) {
        const int second = frame / 100;
        // Who speaks, and from where: the middle, then left and right in turns of 2 s.
        const int talker = second < kSwitch ? 0 : 1 + ((second - kSwitch) / 2) % 2;
        const auto gains = tgcalls::spatial::gainsForAzimuth(talker == 0 ? 0.0f : (talker == 1 ? -40.0f : 40.0f));
        for (int i = 0; i < kFrame; ++i) {
            render[i] = static_cast<int16_t>(std::clamp(voices[talker][position + i] * 0.5f, -32767.0f, 32767.0f));
        }
        tgcalls::spatial::panInPlace(render.data(), kFrame, gains, gains);
        for (int i = 0; i < kFrame; ++i) {
            history[0].push_back(render[2 * i]);
            history[1].push_back(render[2 * i + 1]);
            const size_t now = position + i;
            float echo = 0.0f;
            for (int channel = 0; channel < 2; ++channel) {
                for (int k = 0; k < kTail && size_t(k + 640) <= now; ++k) {
                    echo += impulse[channel][k] * history[channel][now - 640 - k];
                }
            }
            capture[i] = static_cast<int16_t>(std::clamp(echo + noise(random) * 3.0f, -32767.0f, 32767.0f));
        }
        position += kFrame;
        std::vector<int16_t> renderOut(render.size());
        apm->ProcessReverseStream(render.data(), renderConfig, renderConfig, renderOut.data());
        apm->set_stream_delay_ms(20);
        apm->ProcessStream(capture.data(), captureConfig, captureConfig, output.data());
        for (int i = 0; i < kFrame; ++i) {
            in[second] += double(capture[i]) * capture[i];
            out[second] += double(output[i]) * output[i];
        }
    }
    std::vector<double> reduction;
    for (int second = 0; second < kSeconds; ++second) {
        reduction.push_back(10.0 * std::log10((in[second] + 1.0) / (out[second] + 1.0)));
    }
    return reduction;
}

double worst(std::vector<double> const &values, int from, int to) {
    return *std::min_element(values.begin() + from, values.begin() + to);
}

} // namespace

int main() {
    const std::vector<float> voices[3] = {voice(1), voice(2), voice(3)};
    const auto ordinary = run(false, voices);
    const auto kept = run(true, voices);
    for (auto const *values : {&ordinary, &kept}) {
        std::printf("%-22s", values == &ordinary ? "default (detection on)" : "Spatial Voices config");
        for (double value : *values) {
            std::printf(" %.0f", value);
        }
        std::printf("\n");
    }
    const double settled = worst(kept, 10, kSwitch);
    const double at = worst(kept, kSwitch, kSwitch + 6);
    std::printf("worst second in the 6 s after the first side voice: default %.0f dB, Spatial Voices %.0f dB (before it %.0f dB)\n",
        worst(ordinary, kSwitch, kSwitch + 6), at, settled);
    // No collapse when the sides start: within 15 dB of the worst settled second, and still strong cancellation.
    const bool ok = at > settled - 15.0 && at > 20.0;
    std::printf("%s\n", ok ? "PASS" : "FAILED");
    return ok ? 0 : 1;
}
