#include "CustomExternalCapturer.h"

#import <AVFoundation/AVFoundation.h>

#include "rtc_base/logging.h"
#import "base/RTCLogging.h"
#import "base/RTCVideoFrameBuffer.h"
#import "TGRTCCVPixelBuffer.h"
#import "sdk/objc/native/src/objc_video_track_source.h"
#import "sdk/objc/native/src/objc_frame_buffer.h"
//#import "api/video_track_source_proxy.h"

#import "helpers/UIDevice+RTCDevice.h"

#import "helpers/AVCaptureSession+DevicePosition.h"
#import "helpers/RTCDispatcher+Private.h"
#import "base/RTCVideoFrame.h"

#include "common_video/libyuv/include/webrtc_libyuv.h"
#include "rtc_base/checks.h"
#include "rtc_base/logging.h"
#include "third_party/libyuv/include/libyuv.h"
#include "pc/video_track_source_proxy.h"

#include "DarwinVideoSource.h"
#import "TGRTCScreenVideoRange.h"

static const int64_t kNanosecondsPerSecond = 1000000000;

static tgcalls::DarwinVideoTrackSource *getObjCVideoSource(const webrtc::scoped_refptr<webrtc::VideoTrackSourceInterface> nativeSource) {
    webrtc::VideoTrackSourceProxy *proxy_source =
    static_cast<webrtc::VideoTrackSourceProxy *>(nativeSource.get());
    return static_cast<tgcalls::DarwinVideoTrackSource *>(proxy_source->internal());
}

@interface CustomExternalCapturer () {
    webrtc::scoped_refptr<webrtc::VideoTrackSourceInterface> _source;
}

@end

@implementation CustomExternalCapturer

- (instancetype)initWithSource:(webrtc::scoped_refptr<webrtc::VideoTrackSourceInterface>)source {
    self = [super init];
    if (self != nil) {
        _source = source;
    }
    return self;
}

- (void)dealloc {
}

+ (void)passPixelBuffer:(CVPixelBufferRef)pixelBuffer sampleBufferReference:(CMSampleBufferRef)sampleBufferReference rotation:(RTCVideoRotation)rotation toSource:(webrtc::scoped_refptr<webrtc::VideoTrackSourceInterface>)source croppingBuffer:(std::vector<uint8_t> &)croppingBuffer directFrames:(tgcalls::DirectScreenFrames &)directFrames {
    CVPixelBufferRef directPicture = directFrames.take(pixelBuffer);
    if (directPicture) {
        // The captured picture goes on as it is, no I420 copy. A width or height that is not a multiple of four is
        // rounded down as below, by scaling: recorded on the buffer, so whoever consumes it does it once.
        const int bufferWidth = (int)CVPixelBufferGetWidth(directPicture);
        const int bufferHeight = (int)CVPixelBufferGetHeight(directPicture);
        // The encoder takes the matrix from the picture. One without a tag gets the one the copy path writes.
        CFStringRef matrix = TGRTCCopyFrameYCbCrMatrix(directPicture);
        if (matrix) {
            CFRelease(matrix);
        } else {
            TGRTCTagLimitedRangeBT601(directPicture);
        }
        TGRTCCVPixelBuffer *directBuffer = [[TGRTCCVPixelBuffer alloc] initWithPixelBuffer:directPicture
                                                                              adaptedWidth:bufferWidth - bufferWidth % 4
                                                                             adaptedHeight:bufferHeight - bufferHeight % 4
                                                                                 cropWidth:bufferWidth
                                                                                cropHeight:bufferHeight
                                                                                     cropX:0
                                                                                     cropY:0];
        CVPixelBufferRelease(directPicture);
        directBuffer.deviceRelativeVideoRotation = -1;
        directBuffer.isDirectScreenFrame = true;
        const int64_t directTimeStampNs = CACurrentMediaTime() * kNanosecondsPerSecond;
        RTCVideoFrame *directFrame = [[RTCVideoFrame alloc] initWithBuffer:directBuffer rotation:rotation timeStampNs:directTimeStampNs];
        getObjCVideoSource(source)->OnCapturedFrame(directFrame);
        return;
    }

    TGRTCCVPixelBuffer *rtcPixelBuffer = [[TGRTCCVPixelBuffer alloc] initWithPixelBuffer:pixelBuffer];
    if (sampleBufferReference) {
        [rtcPixelBuffer storeSampleBufferReference:sampleBufferReference];
    }
    rtcPixelBuffer.deviceRelativeVideoRotation = -1;

    int width = rtcPixelBuffer.width;
    int height = rtcPixelBuffer.height;

    width -= width % 4;
    height -= height % 4;

    if (width != rtcPixelBuffer.width || height != rtcPixelBuffer.height) {
        CVPixelBufferRef outputPixelBufferRef = NULL;
        OSType pixelFormat = CVPixelBufferGetPixelFormatType(rtcPixelBuffer.pixelBuffer);
        CVPixelBufferCreate(NULL, width, height, pixelFormat, NULL, &outputPixelBufferRef);
        if (outputPixelBufferRef) {
            int bufferSize = [rtcPixelBuffer bufferSizeForCroppingAndScalingToWidth:width height:height];
            if (croppingBuffer.size() < static_cast<size_t>(bufferSize)) {
                croppingBuffer.resize(bufferSize);
            }
            if ([rtcPixelBuffer cropAndScaleTo:outputPixelBufferRef withTempBuffer:croppingBuffer.data()]) {
                rtcPixelBuffer = [[TGRTCCVPixelBuffer alloc] initWithPixelBuffer:outputPixelBufferRef];
                rtcPixelBuffer.deviceRelativeVideoRotation = -1;
            }
            CVPixelBufferRelease(outputPixelBufferRef);
        }
    }

    int64_t timeStampNs = CACurrentMediaTime() * kNanosecondsPerSecond;
    RTCVideoFrame *videoFrame = [[RTCVideoFrame alloc] initWithBuffer:(id<RTCVideoFrameBuffer>)[rtcPixelBuffer toI420] rotation:rotation timeStampNs:timeStampNs];

    getObjCVideoSource(source)->OnCapturedFrame(videoFrame);
}

@end
