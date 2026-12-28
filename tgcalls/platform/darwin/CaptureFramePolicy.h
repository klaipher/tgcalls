#ifndef TGCALLS_CAPTURE_FRAME_POLICY_H
#define TGCALLS_CAPTURE_FRAME_POLICY_H

#include <cstdint>
#include <deque>

// Decisions of the iOS camera capturer, free of AVFoundation so a host test covers them.

namespace tgcalls {

enum class CaptureFramePlan {
    // Nothing downstream wants this frame (the camera is paused): no conversion, no crop.
    Drop,
    // Today's path: convert the NV12 camera buffer to I420 on the CPU.
    I420,
    // The CVPixelBuffer travels to the encoder as it is.
    Native
};

inline bool isBiPlanar420(uint32_t fourCC) {
    const uint32_t k420f = 0x34323066; // kCVPixelFormatType_420YpCbCr8BiPlanarFullRange
    const uint32_t k420v = 0x34323076; // kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange
    return fourCC == k420f || fourCC == k420v;
}

inline CaptureFramePlan planCameraFrame(bool paused, bool nativeEnabled, bool nativeFailed, uint32_t pixelFormat) {
    if (paused) {
        return CaptureFramePlan::Drop;
    }
    if (nativeEnabled && !nativeFailed && isBiPlanar420(pixelFormat)) {
        return CaptureFramePlan::Native;
    }
    return CaptureFramePlan::I420;
}

enum class CameraCropStrategy {
    None,
    // Today's path: the cropped region is copied into a new CVPixelBuffer.
    CopyToNewBuffer,
    // The frame keeps the camera's buffer and carries the crop rectangle; whoever consumes it crops once.
    LeaveToEncoder
};

inline CameraCropStrategy planCameraCrop(CaptureFramePlan plan, bool cropActive) {
    if (!cropActive || plan == CaptureFramePlan::Drop) {
        return CameraCropStrategy::None;
    }
    return plan == CaptureFramePlan::Native ? CameraCropStrategy::LeaveToEncoder : CameraCropStrategy::CopyToNewBuffer;
}

// Holding camera buffers while the encoder works on them can starve the camera's small buffer
// pool, which AVFoundation reports as dropped frames with reason "OutOfBuffers". A burst of them
// latches the native path off for the rest of the capture, back to the I420 copy.
class NativeCaptureHealth {
public:
    static const int kMaxStarvedFrames = 5;
    static const int64_t kWindowMs = 2000;

    // Returns true when this drop makes the native path fail.
    bool onFrameDropped(bool outOfBuffers, int64_t nowMs) {
        if (_failed || !outOfBuffers) {
            return false;
        }
        _recent.push_back(nowMs);
        while (!_recent.empty() && nowMs - _recent.front() > kWindowMs) {
            _recent.pop_front();
        }
        if ((int)_recent.size() >= kMaxStarvedFrames) {
            _failed = true;
            return true;
        }
        return false;
    }

    bool failed() const {
        return _failed;
    }

private:
    std::deque<int64_t> _recent;
    bool _failed = false;
};

enum class ScreenFramePlan {
    // Today's path: the captured NV12 picture is copied to I420, and the encoder copies it back.
    I420,
    // The captured picture travels to the encoder as it is (ScreenFrameBuffers.h).
    Direct,
    // It travels in a copy of its own format, and the source's buffer is let go at once.
    Copy
};

// ReplayKit and ScreenCaptureKit capture from small buffer pools and the broadcast extension has 50 MB, so at
// most this many captured pictures are out at a time.
static const int kMaxHeldScreenFrames = 3;

// The screen share's external capturer (CustomExternalCapturer, iOS) with CallsRuntimeSwitches::directScreenShare.
inline ScreenFramePlan planScreenFrame(bool enabled, uint32_t pixelFormat, bool ioSurfaceBacked, int held) {
    // Full-range NV12 only, which is what ReplayKit captures. It reaches the peer tagged as full range; the I420
    // path sends the same values tagged as video range, so the peer's contrast differs between the two. The
    // H.264 session starts in that path's video-range format and is rebuilt once for the first direct picture.
    // Video-range pictures come from the live-story camera, which uses this capturer too.
    const uint32_t k420f = 0x34323066;
    if (!enabled || pixelFormat != k420f) {
        return ScreenFramePlan::I420;
    }
    if (!ioSurfaceBacked || held >= kMaxHeldScreenFrames) {
        return ScreenFramePlan::Copy;
    }
    return ScreenFramePlan::Direct;
}

// The camera runs at the rate the adapter wants when its format allows, so frames the adapter
// would drop are never produced. Never raises the rate above the one configured.
inline int chooseCaptureFps(int targetFps, int currentFps, double minSupportedFps, double maxSupportedFps) {
    if (targetFps <= 0 || targetFps >= currentFps) {
        return currentFps;
    }
    if (minSupportedFps <= (double)targetFps && (double)targetFps <= maxSupportedFps) {
        return targetFps;
    }
    return currentFps;
}

} // namespace tgcalls

#endif
