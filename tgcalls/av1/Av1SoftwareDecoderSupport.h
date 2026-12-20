#ifndef TGCALLS_AV1_AV1SOFTWAREDECODERSUPPORT_H
#define TGCALLS_AV1_AV1SOFTWAREDECODERSUPPORT_H

#include <algorithm>
#include <cstdint>

namespace tgcalls {

// Retry policy for starting dav1d after VideoToolbox gave up. A failed start (Configure refused, out of memory) used to
// be retried on every incoming frame; now the attempts are spaced out and, after kMaxAttempts failures, the stream stays
// without dav1d for good (the caller logs it once and reports errors to WebRTC, which rate-limits its keyframe requests).
class Av1SoftwareStartBackoff {
public:
    static constexpr int kMaxAttempts = 3;
    static constexpr int64_t kFirstDelayMs = 500;

    // True when the caller may try to start dav1d now. While the incoming video is dropped (app backgrounded without
    // Picture in Picture) never: a retry that came due in the background waits, spends no attempt, and runs on the
    // first frame once video is shown again.
    bool mayAttempt(int64_t nowMs, bool incomingVideoDropped) const {
        if (incomingVideoDropped) {
            return false;
        }
        return mayAttempt(nowMs);
    }

    bool mayAttempt(int64_t nowMs) const {
        if (_gaveUp) {
            return false;
        }
        return _failures == 0 || nowMs >= _nextAttemptMs;
    }

    // Returns true exactly once, on the failure that ends the retries (the moment to log).
    bool noteFailure(int64_t nowMs) {
        if (_gaveUp) {
            return false;
        }
        _failures += 1;
        if (_failures >= kMaxAttempts) {
            _gaveUp = true;
            return true;
        }
        _nextAttemptMs = nowMs + (kFirstDelayMs << (_failures - 1));
        return false;
    }

    void noteSuccess() {
        _failures = 0;
        _nextAttemptMs = 0;
    }

    bool gaveUp() const { return _gaveUp; }

private:
    int _failures = 0;
    int64_t _nextAttemptMs = 0;
    bool _gaveUp = false;
};

// dav1d gives limited range (16-235 luma, 16-240 chroma) unless the stream says full. The call renderers sample the NV12
// planes raw and VideoToolbox hands out full-range 420f, so limited planes are stretched to full range once, here.
inline uint8_t Av1LimitedToFullLuma(uint8_t y) {
    const int v = ((static_cast<int>(y) - 16) * 255 + 109) / 219;
    return static_cast<uint8_t>(std::min(255, std::max(0, v)));
}

inline uint8_t Av1LimitedToFullChroma(uint8_t c) {
    const int d = static_cast<int>(c) - 128;
    const int scaled = d >= 0 ? (d * 255 + 112) / 224 : -((-d * 255 + 112) / 224);
    return static_cast<uint8_t>(std::min(255, std::max(0, 128 + scaled)));
}

// In place on a biplanar NV12 buffer. The chroma plane is (width + 1) / 2 interleaved pairs by (height + 1) / 2 rows.
inline void Av1ExpandNV12LimitedToFull(uint8_t *yPlane, int yStride, uint8_t *uvPlane, int uvStride, int width, int height) {
    uint8_t lumaTable[256];
    uint8_t chromaTable[256];
    for (int i = 0; i < 256; i++) {
        lumaTable[i] = Av1LimitedToFullLuma(static_cast<uint8_t>(i));
        chromaTable[i] = Av1LimitedToFullChroma(static_cast<uint8_t>(i));
    }
    for (int row = 0; row < height; row++) {
        uint8_t *line = yPlane + static_cast<int64_t>(row) * yStride;
        for (int x = 0; x < width; x++) {
            line[x] = lumaTable[line[x]];
        }
    }
    const int chromaBytes = ((width + 1) / 2) * 2;
    const int chromaRows = (height + 1) / 2;
    for (int row = 0; row < chromaRows; row++) {
        uint8_t *line = uvPlane + static_cast<int64_t>(row) * uvStride;
        for (int x = 0; x < chromaBytes; x++) {
            line[x] = chromaTable[line[x]];
        }
    }
}

} // namespace tgcalls

#endif
