#import <TargetConditionals.h>
#if TARGET_OS_OSX

#ifndef TGCALLS_SCREEN_CAPTURE_KIT_CONFIGURATION_H
#define TGCALLS_SCREEN_CAPTURE_KIT_CONFIGURATION_H

#import <Foundation/Foundation.h>
#import <CoreMedia/CoreMedia.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>

NS_ASSUME_NONNULL_BEGIN

void TGScreenCaptureTagFrame(CVPixelBufferRef pixelBuffer) API_AVAILABLE(macos(12.0));

NS_ASSUME_NONNULL_END

#endif

#endif // TARGET_OS_OSX
