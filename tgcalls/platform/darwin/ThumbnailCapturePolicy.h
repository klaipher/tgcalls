#ifndef TGCALLS_THUMBNAIL_CAPTURE_POLICY_H
#define TGCALLS_THUMBNAIL_CAPTURE_POLICY_H

#include <algorithm>
#include <cstdint>

// Decisions of the macOS screen-share picker tiles and live preview, free of ScreenCaptureKit so a host test covers them.
// The picker asks for one source at a tile size and a frame rate: the 0.5 fps tiles take one ScreenCaptureKit screenshot
// per tick, the 24 fps live preview runs one SCStream. Nothing here caps or gates an animation: the frame rate the
// caller asked for is the frame rate it gets.

namespace tgcalls {
namespace thumbnailpolicy {

enum class Mode {
    // One SCScreenshotManager image per tick, already scaled to the tile by the GPU.
    Screenshot,
    // One SCStream at the preview size.
    Stream
};

// Anything that updates a few times a second at most is a tile; a smooth preview is a stream.
constexpr double kScreenshotMaxFps = 2.0;

// Tiles are drawn on Retina screens: capture up to this many pixels per point of the tile size.
constexpr int kTileBackingScale = 2;

inline Mode modeForFps(double fps) {
    return fps <= kScreenshotMaxFps ? Mode::Screenshot : Mode::Stream;
}

struct PixelSize {
    int width = 0;
    int height = 0;
    bool valid() const { return width >= 4 && height >= 4; }
};

// The size to ask ScreenCaptureKit for: the content fitted into the tile (times the backing scale), keeping the
// aspect ratio, never larger than the tile and never larger than the content itself, both sides a multiple of 4
// (the video path wants that). A source with no usable size returns an invalid size, and the caller reports an error
// instead of capturing.
inline PixelSize captureSize(int contentWidth, int contentHeight, int tileWidth, int tileHeight, int backingScale = kTileBackingScale) {
    if (contentWidth <= 0 || contentHeight <= 0 || tileWidth <= 0 || tileHeight <= 0 || backingScale <= 0) {
        return {};
    }
    const int64_t maxWidth = static_cast<int64_t>(tileWidth) * backingScale;
    const int64_t maxHeight = static_cast<int64_t>(tileHeight) * backingScale;
    // scale = min(1, maxWidth / contentWidth, maxHeight / contentHeight), kept in integers.
    int64_t width = contentWidth;
    int64_t height = contentHeight;
    if (width > maxWidth) {
        height = height * maxWidth / width;
        width = maxWidth;
    }
    if (height > maxHeight) {
        width = width * maxHeight / height;
        height = maxHeight;
    }
    width -= width % 4;
    height -= height % 4;
    PixelSize result;
    result.width = static_cast<int>(std::max<int64_t>(width, 0));
    result.height = static_cast<int>(std::max<int64_t>(height, 0));
    if (!result.valid()) {
        return {};
    }
    return result;
}

// A tile asks for one frame at a time: a request that is still in flight is not stacked with another (back-pressure on a
// slow ScreenCaptureKit call, not a cap on the frame rate: the next tick after the answer asks again).
class InFlightGate {
public:
    bool tryBegin() {
        if (_inFlight) {
            return false;
        }
        _inFlight = true;
        return true;
    }
    void end() { _inFlight = false; }
    bool inFlight() const { return _inFlight; }

private:
    bool _inFlight = false;
};

// A source that is not in ScreenCaptureKit's content any more (window closed, display unplugged) is an error the picker
// hears once; later ticks stay quiet until the picker asks for the source again.
class FatalOnce {
public:
    // True the first time only.
    bool report() {
        if (_reported) {
            return false;
        }
        _reported = true;
        return true;
    }
    bool reported() const { return _reported; }

private:
    bool _reported = false;
};

// A source that vanished from a cached content list is looked up once more in a fresh list before it counts as missing.
inline bool shouldRefreshContentBeforeGivingUp(bool foundInCachedContent, bool contentWasFresh) {
    return !foundInCachedContent && !contentWasFresh;
}

} // namespace thumbnailpolicy
} // namespace tgcalls

#endif
