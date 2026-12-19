#ifndef TGCALLS_SCREEN_CAPTURE_KIT_THUMBNAILER_H
#define TGCALLS_SCREEN_CAPTURE_KIT_THUMBNAILER_H

// macOS screen-share picker, ScreenCaptureKit only: the list of displays and windows, the 0.5 fps tiles and the live
// preview. Plain C++ interface (the .cpp files of the picker include it); the implementation is ScreenCaptureKitThumbnailer.mm.
// The Mac build of WebRTC no longer contains a screen or window capturer (CGDisplayStream and CGWindowListCreateImage are
// obsoleted in macOS 15), so these classes are the only way a picker tile gets its picture.
// Every callback runs on the main queue, the queue the picker's CaptureScheduler already uses.

#ifdef WEBRTC_MAC

#include <functional>
#include <memory>
#include <vector>

#include "api/video/video_frame.h"
#include "modules/desktop_capture/desktop_capturer.h"
#include "tgcalls/desktop_capturer/DesktopCaptureSource.h"

namespace tgcalls {

// Displays (CGDirectDisplayID) or on-screen application windows (CGWindowID): the same ids ScreenCaptureKit uses
// (SCDisplay.displayID, SCWindow.windowID). Synchronous and cheap, so the picker can list on the main thread.
bool ListMacDesktopSources(bool windows, std::vector<DesktopCaptureSource> *result);

// A DesktopCapturer for 0.5 fps tiles: every CaptureFrame() starts one SCScreenshotManager image at the tile size and
// delivers it to the callback on the main queue when it is ready (a request still in flight is not stacked).
// The frame is BGRA at the size the tile needs, so the callback does no scaling.
std::unique_ptr<webrtc::DesktopCapturer> CreateScreenshotThumbnailCapturer(
    DesktopCaptureSource source,
    DesktopCaptureSourceData data);

// The 24 fps live preview: one SCStream at the preview size (not one screenshot per frame).
class StreamThumbnail {
public:
    virtual ~StreamThumbnail() = default;
    virtual void start() = 0;
    virtual void stop() = 0;
};

std::unique_ptr<StreamThumbnail> CreateStreamThumbnail(
    DesktopCaptureSource source,
    DesktopCaptureSourceData data,
    std::function<void(const webrtc::VideoFrame &)> onFrame,
    std::function<void()> onFatalError,
    std::function<void(bool)> onPause);

} // namespace tgcalls

#endif // WEBRTC_MAC

#endif
