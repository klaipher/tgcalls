#import <TargetConditionals.h>
#if TARGET_OS_OSX

#ifndef TGCALLS_SCREEN_CAPTURE_KIT_CONFIGURATION_H
#define TGCALLS_SCREEN_CAPTURE_KIT_CONFIGURATION_H

#import <Foundation/Foundation.h>
#import <CoreMedia/CoreMedia.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>

NS_ASSUME_NONNULL_BEGIN

void TGScreenCaptureTagFrame(CVPixelBufferRef pixelBuffer) API_AVAILABLE(macos(12.0));

// The configuration of one picker tile or one frame of the live preview: BGRA (the picker draws it as it is), the
// requested size, no cursor unless asked for, a shallow queue. `fps` is the frame interval of a stream; a screenshot ignores it.
SCStreamConfiguration *TGScreenCaptureThumbnailConfiguration(size_t width, size_t height, BOOL showsCursor, double fps) API_AVAILABLE(macos(12.3));

NS_ASSUME_NONNULL_END

#endif

#endif // TARGET_OS_OSX
