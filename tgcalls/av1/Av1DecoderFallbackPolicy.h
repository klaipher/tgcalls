#ifndef TGCALLS_AV1_AV1DECODERFALLBACKPOLICY_H
#define TGCALLS_AV1_AV1DECODERFALLBACKPOLICY_H

namespace tgcalls {

// Why Av1VideoToolboxDecoder::Decode did not produce a frame.
enum class Av1DecodeFailure {
    // Decoded.
    None,
    // No sequence header yet (or an empty sample): the sender's next keyframe fixes it, VideoToolbox is not at fault.
    NeedsKeyframe,
    // This frame failed (VideoToolbox status, bad sample); the session may still be fine.
    Frame,
    // The session cannot be had: creation failed, or it stayed invalid after a rebuild. Can be a passing state (the
    // system invalidates sessions around a background trip), so it switches only when it repeats.
    Session,
};

// When a call's AV1 decoder gives up on VideoToolbox for the rest of the stream and continues on dav1d (software). The
// factory picks VideoToolbox once, from the chip; this keeps a chip that claims hardware AV1 but fails in practice
// (invalid sessions that do not recover, repeated decode errors) from leaving the call without video.
class Av1DecoderFallbackPolicy {
public:
    static constexpr int kMaxConsecutiveFrameFailures = 3;
    static constexpr int kMaxConsecutiveSessionFailures = 3;

    // Feeds one VideoToolbox result; true when the decoder must switch to software now (and stays switched).
    bool noteResult(Av1DecodeFailure failure) {
        if (_switched) {
            return false;
        }
        switch (failure) {
        case Av1DecodeFailure::None:
            _consecutiveFailures = 0;
            _consecutiveSessionFailures = 0;
            return false;
        case Av1DecodeFailure::NeedsKeyframe:
            return false;
        case Av1DecodeFailure::Frame:
            _consecutiveFailures += 1;
            if (_consecutiveFailures < kMaxConsecutiveFrameFailures) {
                return false;
            }
            break;
        case Av1DecodeFailure::Session:
            // Repeated without a single decoded frame in between; a rebuild that works resets it through None.
            _consecutiveSessionFailures += 1;
            if (_consecutiveSessionFailures < kMaxConsecutiveSessionFailures) {
                return false;
            }
            break;
        }
        _switched = true;
        return true;
    }

    bool switched() const { return _switched; }

private:
    int _consecutiveFailures = 0;
    int _consecutiveSessionFailures = 0;
    bool _switched = false;
};

} // namespace tgcalls

#endif
