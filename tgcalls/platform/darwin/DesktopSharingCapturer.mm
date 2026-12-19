#import "DesktopSharingCapturer.h"

#include "modules/desktop_capture/desktop_and_cursor_composer.h"
#include "modules/desktop_capture/desktop_capturer_differ_wrapper.h"
#include "third_party/libyuv/include/libyuv.h"
#include "api/video/i420_buffer.h"
#include "common_video/libyuv/include/webrtc_libyuv.h"
#include "rtc_base/checks.h"
#include "rtc_base/logging.h"
#include "third_party/libyuv/include/libyuv.h"

#include "tgcalls/desktop_capturer/DesktopCaptureSource.h"
#include "tgcalls/desktop_capturer/DesktopCaptureSourceManager.h"
#include "DarwinVideoSource.h"

#import "helpers/RTCDispatcher+Private.h"
#import "tgcalls/platform/darwin/ScreenCaptureKitCapturer.h"
#import "tgcalls/platform/darwin/DesktopSharingFallbackPolicy.h"
#import <QuartzCore/QuartzCore.h>

static tgcalls::DarwinVideoTrackSource *getObjCVideoSource(const webrtc::scoped_refptr<webrtc::VideoTrackSourceInterface> nativeSource) {
    webrtc::VideoTrackSourceProxy *proxy_source =
    static_cast<webrtc::VideoTrackSourceProxy *>(nativeSource.get());
    return static_cast<tgcalls::DarwinVideoTrackSource *>(proxy_source->internal());
}

// Nanogram: screen sharing is ScreenCaptureKit only. The old webrtc desktop capturer (CGDisplayStream,
// CGWindowListCreateImage) is obsoleted in macOS 15 and is not in the Mac build any more; a capturer that cannot be created
// is a fatal error for the share (DesktopSharingFallbackPolicy.h), never a second capture path.
@implementation DesktopSharingCapturer {
    ScreenCaptureKitCapturer *_screenCaptureKitCapturer;
    BOOL _isPaused;
}
- (instancetype)initWithSource:(webrtc::scoped_refptr<webrtc::VideoTrackSourceInterface>)trackSource captureSource:(tgcalls::DesktopCaptureSource)captureSource {
    self = [super init];
    if (self != nil) {
        tgcalls::DesktopCaptureSourceData data{
	        /*.aspectSize = */{ 1920, 1080 },
	        /*.fps = */25,
	        /*.captureMouse = */true,
        };
        _screenCaptureKitCapturer = [[ScreenCaptureKitCapturer alloc] initWithSource:captureSource data:data frameReceived:^(RTC_OBJC_TYPE(RTCVideoFrame) *frame) {
            getObjCVideoSource(trackSource)->OnCapturedFrame(frame);
        }];
    }
    return self;
}

-(void)setOnFatalError:(std::function<void ()>)error {
    NSUserDefaults *defaults = [NSUserDefaults standardUserDefaults];
    const auto decision = tgcalls::sharingpolicy::decide(_screenCaptureKitCapturer != nil, [defaults boolForKey:@"TGCallsDisableScreenCaptureKit"], [defaults boolForKey:@"tgcalls.useLegacyScreenCapture"]);
    if (decision == tgcalls::sharingpolicy::Decision::ReportFatalError) {
        if (error) {
            dispatch_async(dispatch_get_main_queue(), ^{
                error();
            });
        }
        return;
    }
    [_screenCaptureKitCapturer setOnFatalError:error];
}
-(void)setOnPause:(std::function<void (bool)>)pause {
    [_screenCaptureKitCapturer setOnPause:pause];
}

-(void)start {
    [_screenCaptureKitCapturer start];
}

-(void)stop {
    [_screenCaptureKitCapturer stop];
}

- (void)setIsEnabled:(bool)isEnabled {
    BOOL updated = _isPaused != !isEnabled;
    _isPaused = !isEnabled;
    if (updated) {
        if (isEnabled) {
            [self start];
        } else {
            [self stop];
        }
    }
}

- (void)setPreferredCaptureAspectRatio:(float)aspectRatio {
}

- (void)setUncroppedSink:(std::shared_ptr<webrtc::VideoSinkInterface<webrtc::VideoFrame> >)sink {
    [_screenCaptureKitCapturer setSecondaryOutput:sink];
}

@end
