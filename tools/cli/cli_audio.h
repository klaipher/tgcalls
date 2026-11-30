// Audio ends of the CLI's p2p/reflector calls: what each side's fake microphone sends (a 440 Hz
// sine, or a WAV file looped) and what its fake speaker plays out, both paced on a wall-clock
// schedule (10 ms per callback, no drift), and optionally written to WAV files so a run can be
// scored offline (--record-playout: the sent reference and the played-out audio per side).
#pragma once

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "FakeAudioDeviceModule.h"

namespace tgcalls_cli {

// 16-bit PCM mono WAV, 48 kHz. Thread-safe; the header is rewritten on close().
class WavWriter {
public:
    static std::shared_ptr<WavWriter> open(const std::string &path, uint32_t sampleRate);
    ~WavWriter();

    // Interleaved int16 frames; writes the first channel.
    void writeInterleaved(const int16_t *samples, size_t frames, size_t channels);
    void close();
    const std::string &path() const { return path_; }
    uint64_t framesWritten() const;

private:
    WavWriter(FILE *file, std::string path, uint32_t sampleRate);
    void writeHeaderLocked();

    mutable std::mutex mutex_;
    FILE *file_ = nullptr;
    const std::string path_;
    const uint32_t sampleRate_;
    uint64_t frames_ = 0;
};

// Reads a 16-bit PCM WAV (mono or stereo) into mono samples. Fails on anything else.
bool readWavMono(const std::string &path, std::vector<int16_t> *samples, uint32_t *sampleRate, std::string *error);

// Keeps a callback loop on a 10 ms grid: returns how long to wait until the next slot.
class Pacer {
public:
    int32_t nextWaitUs();

private:
    bool started_ = false;
    std::chrono::steady_clock::time_point next_;
};

class SourceRecorder final : public tgcalls::FakeAudioDeviceModule::Recorder {
public:
    // `loop` empty: a 440 Hz sine. Otherwise the 48 kHz mono samples, repeated.
    SourceRecorder(std::vector<int16_t> loop, std::shared_ptr<WavWriter> reference);

    tgcalls::AudioFrame Record() override;
    int32_t WaitForUs() override;

private:
    static constexpr size_t kSampleRate = 48000;
    static constexpr size_t kChannels = 2;
    static constexpr size_t kFrameSamples = 480;

    std::vector<int16_t> loop_;
    std::shared_ptr<WavWriter> reference_;
    std::vector<int16_t> buffer_;
    uint64_t position_ = 0;
    Pacer pacer_;
};

class PlayoutRenderer final : public tgcalls::FakeAudioDeviceModule::Renderer {
public:
    explicit PlayoutRenderer(std::shared_ptr<WavWriter> playout);

    bool Render(const tgcalls::AudioFrame &frame) override;
    int32_t WaitForUs() override;

private:
    std::shared_ptr<WavWriter> playout_;
    Pacer pacer_;
};

} // namespace tgcalls_cli
