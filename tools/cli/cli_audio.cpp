#include "cli_audio.h"

#include <cmath>
#include <cstring>

namespace tgcalls_cli {

namespace {

void putLe16(uint8_t *p, uint16_t v) {
    p[0] = uint8_t(v);
    p[1] = uint8_t(v >> 8);
}

void putLe32(uint8_t *p, uint32_t v) {
    p[0] = uint8_t(v);
    p[1] = uint8_t(v >> 8);
    p[2] = uint8_t(v >> 16);
    p[3] = uint8_t(v >> 24);
}

uint16_t getLe16(const uint8_t *p) {
    return uint16_t(p[0] | (p[1] << 8));
}

uint32_t getLe32(const uint8_t *p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

} // namespace

std::shared_ptr<WavWriter> WavWriter::open(const std::string &path, uint32_t sampleRate) {
    FILE *file = fopen(path.c_str(), "wb");
    if (!file) {
        return nullptr;
    }
    auto writer = std::shared_ptr<WavWriter>(new WavWriter(file, path, sampleRate));
    std::lock_guard<std::mutex> lock(writer->mutex_);
    writer->writeHeaderLocked();
    return writer;
}

WavWriter::WavWriter(FILE *file, std::string path, uint32_t sampleRate) :
    file_(file), path_(std::move(path)), sampleRate_(sampleRate) {
}

WavWriter::~WavWriter() {
    close();
}

void WavWriter::writeHeaderLocked() {
    uint8_t header[44];
    const uint32_t dataBytes = uint32_t(std::min<uint64_t>(frames_ * 2, 0xFFFFFFFFull - 36));
    memcpy(header, "RIFF", 4);
    putLe32(header + 4, 36 + dataBytes);
    memcpy(header + 8, "WAVE", 4);
    memcpy(header + 12, "fmt ", 4);
    putLe32(header + 16, 16);
    putLe16(header + 20, 1);              // PCM
    putLe16(header + 22, 1);              // mono
    putLe32(header + 24, sampleRate_);
    putLe32(header + 28, sampleRate_ * 2);
    putLe16(header + 32, 2);
    putLe16(header + 34, 16);
    memcpy(header + 36, "data", 4);
    putLe32(header + 40, dataBytes);
    fseek(file_, 0, SEEK_SET);
    fwrite(header, 1, sizeof(header), file_);
    fseek(file_, 0, SEEK_END);
}

void WavWriter::writeInterleaved(const int16_t *samples, size_t frames, size_t channels) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!file_ || channels == 0) {
        return;
    }
    std::vector<uint8_t> bytes(frames * 2);
    for (size_t i = 0; i < frames; i++) {
        putLe16(bytes.data() + i * 2, uint16_t(samples[i * channels]));
    }
    fwrite(bytes.data(), 1, bytes.size(), file_);
    frames_ += frames;
}

void WavWriter::close() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!file_) {
        return;
    }
    writeHeaderLocked();
    fclose(file_);
    file_ = nullptr;
}

uint64_t WavWriter::framesWritten() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return frames_;
}

bool readWavMono(const std::string &path, std::vector<int16_t> *samples, uint32_t *sampleRate, std::string *error) {
    FILE *file = fopen(path.c_str(), "rb");
    if (!file) {
        *error = "cannot open " + path;
        return false;
    }
    std::vector<uint8_t> data;
    uint8_t chunk[65536];
    size_t n;
    while ((n = fread(chunk, 1, sizeof(chunk), file)) > 0) {
        data.insert(data.end(), chunk, chunk + n);
    }
    fclose(file);
    if (data.size() < 12 || memcmp(data.data(), "RIFF", 4) != 0 || memcmp(data.data() + 8, "WAVE", 4) != 0) {
        *error = "not a RIFF/WAVE file";
        return false;
    }
    uint16_t format = 0, channels = 0, bits = 0;
    uint32_t rate = 0;
    size_t offset = 12;
    const uint8_t *pcm = nullptr;
    size_t pcmBytes = 0;
    while (offset + 8 <= data.size()) {
        const uint32_t size = getLe32(data.data() + offset + 4);
        const size_t body = offset + 8;
        if (memcmp(data.data() + offset, "fmt ", 4) == 0 && size >= 16 && body + 16 <= data.size()) {
            format = getLe16(data.data() + body);
            channels = getLe16(data.data() + body + 2);
            rate = getLe32(data.data() + body + 4);
            bits = getLe16(data.data() + body + 14);
            if (format == 0xFFFE && size >= 26 && body + 26 <= data.size()) {
                format = getLe16(data.data() + body + 24); // WAVE_FORMAT_EXTENSIBLE sub-format
            }
        } else if (memcmp(data.data() + offset, "data", 4) == 0) {
            pcm = data.data() + body;
            pcmBytes = std::min<size_t>(size, data.size() - body);
            break;
        }
        offset = body + size + (size & 1);
    }
    if (format != 1 || bits != 16 || (channels != 1 && channels != 2) || !pcm) {
        *error = "need 16-bit PCM, mono or stereo";
        return false;
    }
    const size_t frames = pcmBytes / (2 * channels);
    samples->resize(frames);
    for (size_t i = 0; i < frames; i++) {
        (*samples)[i] = int16_t(getLe16(pcm + i * 2 * channels));
    }
    *sampleRate = rate;
    return true;
}

int32_t Pacer::nextWaitUs() {
    const auto now = std::chrono::steady_clock::now();
    if (!started_) {
        started_ = true;
        next_ = now;
    }
    next_ += std::chrono::milliseconds(10);
    if (next_ < now - std::chrono::milliseconds(200)) {
        // Far behind (the process was stalled): start a new grid rather than burst.
        next_ = now;
    }
    const auto wait = std::chrono::duration_cast<std::chrono::microseconds>(next_ - now).count();
    return wait > 0 ? int32_t(wait) : 0;
}

SourceRecorder::SourceRecorder(std::vector<int16_t> loop, std::shared_ptr<WavWriter> reference) :
    loop_(std::move(loop)), reference_(std::move(reference)) {
    buffer_.resize(kFrameSamples * kChannels);
}

tgcalls::AudioFrame SourceRecorder::Record() {
    for (size_t i = 0; i < kFrameSamples; ++i) {
        int16_t sample;
        if (loop_.empty()) {
            const double t = double(position_) / kSampleRate;
            sample = int16_t(3000.0 * std::sin(2.0 * M_PI * 440.0 * t));
        } else {
            sample = loop_[position_ % loop_.size()];
        }
        for (size_t ch = 0; ch < kChannels; ++ch) {
            buffer_[i * kChannels + ch] = sample;
        }
        ++position_;
    }
    if (reference_) {
        reference_->writeInterleaved(buffer_.data(), kFrameSamples, kChannels);
    }
    tgcalls::AudioFrame frame;
    frame.audio_samples = buffer_.data();
    frame.num_samples = kFrameSamples;
    frame.bytes_per_sample = sizeof(int16_t); // as the original SineRecorder
    frame.num_channels = kChannels;
    frame.samples_per_sec = kSampleRate;
    frame.elapsed_time_ms = 0;
    frame.ntp_time_ms = 0;
    return frame;
}

int32_t SourceRecorder::WaitForUs() {
    return pacer_.nextWaitUs();
}

PlayoutRenderer::PlayoutRenderer(std::shared_ptr<WavWriter> playout) :
    playout_(std::move(playout)) {
}

bool PlayoutRenderer::Render(const tgcalls::AudioFrame &frame) {
    if (playout_ && frame.audio_samples && frame.num_channels > 0) {
        // The playout path's num_samples counts interleaved samples (NeedMorePlayData's
        // nSamplesOut), unlike the record path's per-channel count.
        playout_->writeInterleaved(static_cast<const int16_t *>(frame.audio_samples), frame.num_samples / frame.num_channels, frame.num_channels);
    }
    return true;
}

int32_t PlayoutRenderer::WaitForUs() {
    return pacer_.nextWaitUs();
}

} // namespace tgcalls_cli
