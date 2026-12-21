#import "tgcalls/platform/darwin/ScreenCaptureKitThumbnailer.h"

#if defined(WEBRTC_MAC) && !defined(WEBRTC_IOS)

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include <cstring>

#include "modules/desktop_capture/desktop_frame.h"
#include "modules/desktop_capture/mac/window_list_utils.h"

#import "tgcalls/platform/darwin/ScreenCaptureKitCapturer.h"
#import "tgcalls/platform/darwin/ScreenCaptureKitConfiguration.h"
#include "tgcalls/platform/darwin/ThumbnailCapturePolicy.h"

// SCShareableContent is slow (tens of milliseconds to seconds), so one list is shared by every tile and joined by tiles that
// ask while a request is in flight. A tile whose source is not in the list asks once more for a fresh one before it reports
// the source missing.
API_AVAILABLE(macos(12.3))
@interface TGThumbnailContentCache : NSObject
+ (instancetype)shared;
// `completion` runs on the cache's queue, never on the main queue. `fresh` is YES when the list was fetched for this request.
- (void)contentWithMaxAge:(NSTimeInterval)maxAge completion:(void (^)(SCShareableContent *_Nullable content, BOOL fresh))completion;
@end

@implementation TGThumbnailContentCache {
    dispatch_queue_t _queue;
    SCShareableContent *_content;
    NSDate *_date;
    NSMutableArray<void (^)(SCShareableContent *, BOOL)> *_pending;
}

+ (instancetype)shared {
    static TGThumbnailContentCache *instance = nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        instance = [[TGThumbnailContentCache alloc] init];
    });
    return instance;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _queue = dispatch_queue_create("org.telegram.tgcalls.ThumbnailContent", dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL, QOS_CLASS_UTILITY, 0));
    }
    return self;
}

- (void)contentWithMaxAge:(NSTimeInterval)maxAge completion:(void (^)(SCShareableContent *, BOOL))completion {
    void (^block)(SCShareableContent *, BOOL) = [completion copy];
    dispatch_async(_queue, ^{
        if (maxAge > 0.0 && self->_content != nil && self->_date != nil && -[self->_date timeIntervalSinceNow] < maxAge) {
            block(self->_content, NO);
            return;
        }
        const BOOL joined = self->_pending != nil;
        if (self->_pending == nil) {
            self->_pending = [[NSMutableArray alloc] init];
        }
        [self->_pending addObject:block];
        if (joined) {
            return;
        }
        [SCShareableContent getShareableContentExcludingDesktopWindows:NO onScreenWindowsOnly:NO completionHandler:^(SCShareableContent *content, NSError *error) {
            dispatch_async(self->_queue, ^{
                if (content != nil) {
                    self->_content = content;
                    self->_date = [NSDate date];
                }
                NSArray<void (^)(SCShareableContent *, BOOL)> *blocks = self->_pending;
                self->_pending = nil;
                for (void (^waiting)(SCShareableContent *, BOOL) in blocks) {
                    waiting(content, YES);
                }
            });
        }];
    });
}

@end

namespace tgcalls {
namespace {

namespace policy = thumbnailpolicy;

// ---------------------------------------------------------------- inventory

constexpr uint32_t kMaxDisplays = 16;

// ---------------------------------------------------------------- screenshots

enum class ShotOutcome {
    Frame,
    // The source is gone from ScreenCaptureKit's content: the picker hears about it once.
    SourceMissing,
    // Zero size, a failed screenshot: try again on the next tick.
    Temporary
};

struct ShotResult {
    ShotOutcome outcome = ShotOutcome::Temporary;
    // Owned by the main-queue block that receives this result (it deletes it when it drops the result).
    webrtc::BasicDesktopFrame *frame = nullptr;
};

// Everything the capturer and its completion handlers share. Read and written on the main queue only: the capturer, the
// picker's scheduler and every delivery run there, so there is no lock.
struct ShotState {
    webrtc::DesktopCapturer::Callback *callback = nullptr;
    bool cancelled = false;
    policy::InFlightGate gate;
    policy::FatalOnce fatal;
};

// Copies a CGImage into a new BGRA desktop frame of the image's size.
webrtc::BasicDesktopFrame *frameFromImage(CGImageRef image) {
    const size_t width = CGImageGetWidth(image);
    const size_t height = CGImageGetHeight(image);
    if (width < 4 || height < 4 || width > 16384 || height > 16384) {
        return nullptr;
    }
    auto *frame = new webrtc::BasicDesktopFrame(webrtc::DesktopSize((int)width, (int)height));
    CGColorSpaceRef colorSpace = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef context = CGBitmapContextCreate(frame->data(), width, height, 8, (size_t)frame->stride(), colorSpace, (CGBitmapInfo)kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    CGColorSpaceRelease(colorSpace);
    if (context == nullptr) {
        delete frame;
        return nullptr;
    }
    CGContextDrawImage(context, CGRectMake(0, 0, width, height), image);
    CGContextRelease(context);
    return frame;
}

// Tiles tick every 2 s; the window list is reused across ticks and a missing source triggers one refresh.
static const NSTimeInterval kContentMaxAge = 8.0;

API_AVAILABLE(macos(14.0))
void takeScreenshot(DesktopCaptureSource source, DesktopCaptureSourceData data, std::shared_ptr<ShotState> state, bool allowRefresh);

API_AVAILABLE(macos(14.0))
void finishShot(std::shared_ptr<ShotState> state, ShotResult result) {
    dispatch_async(dispatch_get_main_queue(), ^{
        state->gate.end();
        if (state->cancelled || state->callback == nullptr) {
            delete result.frame;
            return;
        }
        switch (result.outcome) {
            case ShotOutcome::Frame:
                state->callback->OnCaptureResult(webrtc::DesktopCapturer::Result::SUCCESS, std::unique_ptr<webrtc::DesktopFrame>(result.frame));
                break;
            case ShotOutcome::SourceMissing:
                if (state->fatal.report()) {
                    state->callback->OnCaptureResult(webrtc::DesktopCapturer::Result::ERROR_PERMANENT, nullptr);
                }
                break;
            case ShotOutcome::Temporary:
                state->callback->OnCaptureResult(webrtc::DesktopCapturer::Result::ERROR_TEMPORARY, nullptr);
                break;
        }
    });
}

API_AVAILABLE(macos(14.0))
void takeScreenshot(DesktopCaptureSource source, DesktopCaptureSourceData data, std::shared_ptr<ShotState> state, bool allowRefresh) {
    [[TGThumbnailContentCache shared] contentWithMaxAge:(allowRefresh ? kContentMaxAge : 0.0) completion:^(SCShareableContent *content, BOOL fresh) {
        if (content == nil) {
            finishShot(state, {ShotOutcome::Temporary, nullptr});
            return;
        }
        SCContentFilter *filter = nil;
        if (source.isWindow()) {
            for (SCWindow *candidate in content.windows) {
                if ((long long)candidate.windowID == source.uniqueId()) {
                    filter = [[SCContentFilter alloc] initWithDesktopIndependentWindow:candidate];
                    break;
                }
            }
        } else {
            for (SCDisplay *candidate in content.displays) {
                if ((long long)candidate.displayID == source.uniqueId()) {
                    filter = [[SCContentFilter alloc] initWithDisplay:candidate excludingWindows:@[]];
                    break;
                }
            }
        }
        if (filter == nil) {
            if (policy::shouldRefreshContentBeforeGivingUp(false, fresh)) {
                takeScreenshot(source, data, state, false);
            } else {
                finishShot(state, {ShotOutcome::SourceMissing, nullptr});
            }
            return;
        }
        const CGFloat pixelScale = MAX((CGFloat)filter.pointPixelScale, 1.0);
        const policy::PixelSize size = policy::captureSize(
            (int)lround(filter.contentRect.size.width * pixelScale),
            (int)lround(filter.contentRect.size.height * pixelScale),
            data.aspectSize.width,
            data.aspectSize.height);
        if (!size.valid()) {
            finishShot(state, {ShotOutcome::Temporary, nullptr});
            return;
        }
        SCStreamConfiguration *configuration = TGScreenCaptureThumbnailConfiguration((size_t)size.width, (size_t)size.height, data.captureMouse, 0.0);
        [SCScreenshotManager captureImageWithFilter:filter configuration:configuration completionHandler:^(CGImageRef image, NSError *error) {
            webrtc::BasicDesktopFrame *frame = (image != nullptr) ? frameFromImage(image) : nullptr;
            if (frame == nullptr) {
                finishShot(state, {ShotOutcome::Temporary, nullptr});
                return;
            }
            finishShot(state, {ShotOutcome::Frame, frame});
        }];
    }];
}

class ScreenshotThumbnailCapturer final : public webrtc::DesktopCapturer {
public:
    ScreenshotThumbnailCapturer(DesktopCaptureSource source, DesktopCaptureSourceData data)
    : _source(std::move(source))
    , _data(data)
    , _state(std::make_shared<ShotState>()) {
    }

    ~ScreenshotThumbnailCapturer() override {
        // A request that is still in flight finds `cancelled` on the main queue and drops its frame.
        _state->cancelled = true;
        _state->callback = nullptr;
    }

    void Start(Callback *callback) override {
        _state->callback = callback;
    }

    void CaptureFrame() override {
        if (_state->callback == nullptr || _state->cancelled || _state->fatal.reported()) {
            return;
        }
        if (!_state->gate.tryBegin()) {
            return;
        }
        takeScreenshot(_source, _data, _state, true);
    }

    bool GetSourceList(SourceList *) override { return false; }
    bool SelectSource(SourceId) override { return true; }

private:
    DesktopCaptureSource _source;
    DesktopCaptureSourceData _data;
    std::shared_ptr<ShotState> _state;
};

// ---------------------------------------------------------------- live preview

struct StreamState {
    std::function<void(const webrtc::VideoFrame &)> onFrame;
    bool cancelled = false; // main queue only
};

class HopToMainSink final : public webrtc::VideoSinkInterface<webrtc::VideoFrame> {
public:
    explicit HopToMainSink(std::shared_ptr<StreamState> state) : _state(std::move(state)) {
    }
    void OnFrame(const webrtc::VideoFrame &frame) override {
        // Called on ScreenCaptureKit's queue. The frame shares its pixel buffer, copying it is cheap.
        auto state = _state;
        webrtc::VideoFrame copy = frame;
        dispatch_async(dispatch_get_main_queue(), ^{
            if (!state->cancelled && state->onFrame) {
                state->onFrame(copy);
            }
        });
    }

private:
    std::shared_ptr<StreamState> _state;
};

class API_AVAILABLE(macos(12.3)) StreamThumbnailImpl final : public StreamThumbnail {
public:
    StreamThumbnailImpl(
        DesktopCaptureSource source,
        DesktopCaptureSourceData data,
        std::function<void(const webrtc::VideoFrame &)> onFrame,
        std::function<void()> onFatalError,
        std::function<void(bool)> onPause)
    : _state(std::make_shared<StreamState>()) {
        _state->onFrame = std::move(onFrame);
        _capturer = [[ScreenCaptureKitCapturer alloc] initWithSource:source data:data frameReceived:^(RTC_OBJC_TYPE(RTCVideoFrame) *) {
        }];
        [_capturer setSecondaryOutput:std::make_shared<HopToMainSink>(_state)];
        // Both run on the main queue, where `cancelled` is set, so a callback queued before the preview was destroyed
        // never reaches the (possibly freed) owner.
        auto state = _state;
        [_capturer setOnFatalError:[state, f = std::move(onFatalError)]() {
            if (!state->cancelled && f) {
                f();
            }
        }];
        [_capturer setOnPause:[state, f = std::move(onPause)](bool paused) {
            if (!state->cancelled && f) {
                f(paused);
            }
        }];
    }

    ~StreamThumbnailImpl() override {
        _state->cancelled = true;
        [_capturer stop];
    }

    void start() override {
        [_capturer start];
    }

    void stop() override {
        [_capturer stop];
    }

private:
    std::shared_ptr<StreamState> _state;
    ScreenCaptureKitCapturer *_capturer = nil;
};

} // namespace

bool ListMacDesktopSources(bool windows, std::vector<DesktopCaptureSource> *result) {
    if (result == nullptr) {
        return false;
    }
    if (windows) {
        webrtc::DesktopCapturer::SourceList list;
        if (!webrtc::GetWindowList(&list, true, true)) {
            return false;
        }
        for (const auto &source : list) {
            result->emplace_back(source.id, source.title, true);
        }
        return true;
    }
    CGDirectDisplayID displays[kMaxDisplays];
    uint32_t count = 0;
    if (CGGetActiveDisplayList(kMaxDisplays, displays, &count) != kCGErrorSuccess) {
        return false;
    }
    for (uint32_t index = 0; index < count && index < kMaxDisplays; index++) {
        result->emplace_back((long long)displays[index], std::string(), false);
    }
    return true;
}

std::unique_ptr<webrtc::DesktopCapturer> CreateScreenshotThumbnailCapturer(
        DesktopCaptureSource source,
        DesktopCaptureSourceData data) {
    return std::make_unique<ScreenshotThumbnailCapturer>(std::move(source), data);
}

std::unique_ptr<StreamThumbnail> CreateStreamThumbnail(
        DesktopCaptureSource source,
        DesktopCaptureSourceData data,
        std::function<void(const webrtc::VideoFrame &)> onFrame,
        std::function<void()> onFatalError,
        std::function<void(bool)> onPause) {
    return std::make_unique<StreamThumbnailImpl>(std::move(source), data, std::move(onFrame), std::move(onFatalError), std::move(onPause));
}

} // namespace tgcalls

#endif
