#import "TGRTCVideoDecoderAV1.h"

#import "base/RTCVideoFrame.h"
#import "base/RTCVideoFrameBuffer.h"
#import "components/video_frame_buffer/RTCCVPixelBuffer.h"

#include "modules/video_coding/include/video_error_codes.h"
#include "rtc_base/logging.h"
#include "rtc_base/time_utils.h"

#include "api/environment/environment_factory.h"
#include "api/video/encoded_image.h"
#include "api/video/video_frame.h"
#include "api/video_codecs/video_decoder.h"
#include "modules/video_coding/codecs/av1/dav1d_decoder.h"
#include "sdk/objc/native/api/video_frame_buffer.h"

#include "third_party/libyuv/include/libyuv.h"

#include "CallsRuntimeSwitches.h"
#include "av1/Av1DecoderFallbackPolicy.h"
#include "av1/Av1SoftwareDecoderSupport.h"
#include "platform/darwin/Av1VideoToolboxDecoder.h"

#include <functional>
#include <memory>

namespace {

// dav1d's output, handed on as RTCVideoFrames. dav1d calls it from inside Decode, on the decoding thread.
class SoftwareSink final : public webrtc::DecodedImageCallback {
public:
    explicit SoftwareSink(std::function<void(webrtc::VideoFrame &)> handler) : _handler(std::move(handler)) {}

    int32_t Decoded(webrtc::VideoFrame &frame) override {
        _handler(frame);
        return WEBRTC_VIDEO_CODEC_OK;
    }

private:
    std::function<void(webrtc::VideoFrame &)> _handler;
};

} // namespace

// VideoToolbox first; after repeated failures or a session that does not come back (Av1DecoderFallbackPolicy) the rest
// of the stream goes through dav1d, which the decoder factory uses on chips without hardware AV1. The swap frame is
// answered with an error so WebRTC asks for a keyframe, which dav1d needs to start.
@implementation TGRTCVideoDecoderAV1 {
    std::unique_ptr<tgcalls::Av1VideoToolboxDecoder> _decoder;
    tgcalls::Av1DecoderFallbackPolicy _policy;
    tgcalls::Av1SoftwareStartBackoff _softwareBackoff;
    std::unique_ptr<webrtc::VideoDecoder> _software;
    std::unique_ptr<SoftwareSink> _softwareSink;
    // NV12 buffers for dav1d's output: the 1:1 call sinks (GroupCallVideoSink, VideoSampleBufferView) only take
    // CVPixelBuffer-backed native frames, as VideoToolbox gives, and drop an I420 native buffer.
    CVPixelBufferPoolRef _pixelBufferPool;
    int _poolWidth;
    int _poolHeight;
    OSType _poolFormat;
    int _numberOfCores;
    RTCVideoDecoderCallback _callback;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _numberOfCores = 1;
        _pixelBufferPool = nullptr;
        _poolWidth = 0;
        _poolHeight = 0;
        _poolFormat = 0;
    }
    return self;
}

- (void)releasePixelBufferPool {
    if (_pixelBufferPool) {
        CVPixelBufferPoolRelease(_pixelBufferPool);
        _pixelBufferPool = nullptr;
    }
    _poolWidth = 0;
    _poolHeight = 0;
    _poolFormat = 0;
}

// dav1d's I420 (or I444, through ToI420) frame as an NV12 pixel buffer, +1 retained, or null when it cannot be made.
// Always full range (420f), what VideoToolbox gives and what the call renderers sample raw: a limited-range stream (AV1
// without colour information is limited) is stretched from 16-235 to 0-255 after the conversion.
- (CVPixelBufferRef)newNV12PixelBufferFromFrame:(const webrtc::VideoFrame &)frame {
    webrtc::scoped_refptr<webrtc::I420BufferInterface> i420 = frame.video_frame_buffer()->ToI420();
    if (!i420 || i420->width() <= 0 || i420->height() <= 0) {
        return nullptr;
    }
    const int width = i420->width();
    const int height = i420->height();
    const bool fullRange = frame.color_space() && frame.color_space()->range() == webrtc::ColorSpace::RangeID::kFull;
    const OSType format = kCVPixelFormatType_420YpCbCr8BiPlanarFullRange;
    if (!_pixelBufferPool || _poolWidth != width || _poolHeight != height || _poolFormat != format) {
        [self releasePixelBufferPool];
        NSDictionary *attributes = @{
            (id)kCVPixelBufferPixelFormatTypeKey: @(format),
            (id)kCVPixelBufferWidthKey: @(width),
            (id)kCVPixelBufferHeightKey: @(height),
            (id)kCVPixelBufferIOSurfacePropertiesKey: @{},
        };
        CVPixelBufferPoolRef pool = nullptr;
        if (CVPixelBufferPoolCreate(nullptr, nullptr, (__bridge CFDictionaryRef)attributes, &pool) != kCVReturnSuccess || !pool) {
            return nullptr;
        }
        _pixelBufferPool = pool;
        _poolWidth = width;
        _poolHeight = height;
        _poolFormat = format;
    }
    CVPixelBufferRef pixelBuffer = nullptr;
    if (CVPixelBufferPoolCreatePixelBuffer(nullptr, _pixelBufferPool, &pixelBuffer) != kCVReturnSuccess || !pixelBuffer) {
        return nullptr;
    }
    if (CVPixelBufferLockBaseAddress(pixelBuffer, 0) != kCVReturnSuccess) {
        CVPixelBufferRelease(pixelBuffer);
        return nullptr;
    }
    uint8_t *yPlane = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pixelBuffer, 0);
    uint8_t *uvPlane = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(pixelBuffer, 1);
    const int result = (yPlane && uvPlane)
        ? libyuv::I420ToNV12(i420->DataY(), i420->StrideY(), i420->DataU(), i420->StrideU(), i420->DataV(),
                             i420->StrideV(), yPlane, (int)CVPixelBufferGetBytesPerRowOfPlane(pixelBuffer, 0), uvPlane,
                             (int)CVPixelBufferGetBytesPerRowOfPlane(pixelBuffer, 1), width, height)
        : -1;
    if (result == 0 && !fullRange) {
        tgcalls::Av1ExpandNV12LimitedToFull(yPlane, (int)CVPixelBufferGetBytesPerRowOfPlane(pixelBuffer, 0), uvPlane,
                                            (int)CVPixelBufferGetBytesPerRowOfPlane(pixelBuffer, 1), width, height);
    }
    CVPixelBufferUnlockBaseAddress(pixelBuffer, 0);
    if (result != 0) {
        CVPixelBufferRelease(pixelBuffer);
        return nullptr;
    }
    return pixelBuffer;
}

- (NSInteger)startDecodeWithNumberOfCores:(int)numberOfCores {
    _numberOfCores = numberOfCores > 0 ? numberOfCores : 1;
    return WEBRTC_VIDEO_CODEC_OK;
}

- (void)emitFrame:(RTCVideoFrame *)frame {
    RTCVideoDecoderCallback callback = _callback;
    if (callback) {
        callback(frame);
    }
}

- (BOOL)startSoftwareDecoder {
    auto decoder = webrtc::CreateDav1dDecoder(webrtc::CreateEnvironment());
    if (!decoder) {
        return NO;
    }
    webrtc::VideoDecoder::Settings settings;
    settings.set_codec_type(webrtc::kVideoCodecAV1);
    settings.set_number_of_cores(_numberOfCores);
    if (!decoder->Configure(settings)) {
        return NO;
    }
    __unsafe_unretained TGRTCVideoDecoderAV1 *unretainedSelf = self;
    _softwareSink = std::make_unique<SoftwareSink>([unretainedSelf](webrtc::VideoFrame &frame) {
        CVPixelBufferRef pixelBuffer = [unretainedSelf newNV12PixelBufferFromFrame:frame];
        if (!pixelBuffer) {
            RTC_LOG(LS_WARNING) << "TGRTCVideoDecoderAV1: dav1d frame could not be converted, dropped";
            return;
        }
        RTCCVPixelBuffer *buffer = [[RTCCVPixelBuffer alloc] initWithPixelBuffer:pixelBuffer];
        CVPixelBufferRelease(pixelBuffer);
        RTCVideoFrame *objcFrame = [[RTCVideoFrame alloc] initWithBuffer:buffer
                                                                rotation:RTCVideoRotation_0
                                                             timeStampNs:webrtc::TimeNanos()];
        objcFrame.timeStamp = (int32_t)frame.rtp_timestamp();
        [unretainedSelf emitFrame:objcFrame];
    });
    decoder->RegisterDecodeCompleteCallback(_softwareSink.get());
    _software = std::move(decoder);
    return YES;
}

// dav1d is started at most kMaxAttempts times per decoder object, spaced out; after that the stream stays on VideoToolbox
// (which keeps failing and answering with errors, so WebRTC asks for keyframes at its own bounded rate) and this logs once.
- (BOOL)mayStartSoftwareNow {
    // Re-checked on every frame, so a retry that was already due when the app went to the background does not start
    // dav1d there; it waits (no attempt spent) until incoming video is shown again.
    return _softwareBackoff.mayAttempt(webrtc::TimeMillis(), tgcalls::CallsRuntimeSwitches::incomingVideoDropped());
}

- (BOOL)startSoftwareDecoderCounted {
    if ([self startSoftwareDecoder]) {
        _softwareBackoff.noteSuccess();
        return YES;
    }
    if (_softwareBackoff.noteFailure(webrtc::TimeMillis())) {
        RTC_LOG(LS_ERROR) << "TGRTCVideoDecoderAV1: dav1d could not start, giving up; staying on VideoToolbox";
    }
    return NO;
}

- (NSInteger)decodeSoftware:(RTCEncodedImage *)inputImage {
    webrtc::EncodedImage image;
    image.SetEncodedData(webrtc::EncodedImageBuffer::Create((const uint8_t *)inputImage.buffer.bytes, inputImage.buffer.length));
    image.SetRtpTimestamp((uint32_t)inputImage.timeStamp);
    image._encodedWidth = inputImage.encodedWidth > 0 ? (uint32_t)inputImage.encodedWidth : 0;
    image.set_frame_type(inputImage.frameType == RTCFrameTypeVideoFrameKey ? webrtc::VideoFrameType::kVideoFrameKey
                                                                           : webrtc::VideoFrameType::kVideoFrameDelta);
    int32_t result = _software->Decode(image, -1);
    return result == WEBRTC_VIDEO_CODEC_OK ? WEBRTC_VIDEO_CODEC_OK : WEBRTC_VIDEO_CODEC_ERROR;
}

- (NSInteger)decode:(RTCEncodedImage *)inputImage
        missingFrames:(BOOL)missingFrames
    codecSpecificInfo:(__nullable id<RTCCodecSpecificInfo>)info
         renderTimeMs:(int64_t)renderTimeMs {
    if (!inputImage.buffer || inputImage.buffer.length == 0) {
        return WEBRTC_VIDEO_CODEC_ERR_PARAMETER;
    }
    if (!_software && _policy.switched() && [self mayStartSoftwareNow]) {
        // The decision outlives a Release (WebRTC reuses this object when the payload type changes and comes back):
        // VideoToolbox already failed for this stream, so start dav1d directly. The first frame is answered with an
        // error so WebRTC asks for the keyframe dav1d starts from.
        if ([self startSoftwareDecoderCounted]) {
            _decoder.reset();
            return WEBRTC_VIDEO_CODEC_ERROR;
        }
    }
    if (_software) {
        return [self decodeSoftware:inputImage];
    }
    if (!_decoder) {
        // The decoder outlives no call of this object: it is destroyed in releaseDecoder and dealloc, and decodes
        // synchronously, so the block never runs after self is gone.
        __unsafe_unretained TGRTCVideoDecoderAV1 *unretainedSelf = self;
        _decoder = std::make_unique<tgcalls::Av1VideoToolboxDecoder>([unretainedSelf](CVPixelBufferRef pixelBuffer, uint32_t rtpTimestamp) {
            RTCVideoDecoderCallback callback = unretainedSelf->_callback;
            if (!callback) {
                return;
            }
            RTCCVPixelBuffer *frameBuffer = [[RTCCVPixelBuffer alloc] initWithPixelBuffer:pixelBuffer];
            RTCVideoFrame *frame = [[RTCVideoFrame alloc] initWithBuffer:frameBuffer
                                                                rotation:RTCVideoRotation_0
                                                             timeStampNs:webrtc::TimeNanos()];
            frame.timeStamp = (int32_t)rtpTimestamp;
            callback(frame);
        });
    }
    if (!_decoder->Decode((const uint8_t *)inputImage.buffer.bytes, inputImage.buffer.length, (uint32_t)inputImage.timeStamp)) {
        // The system invalidates VideoToolbox sessions while the app is in the background (the app reports the 1:1
        // call as backgrounded without Picture in Picture), and decoding goes on there: those failures are expected
        // and never count; the session is rebuilt on the first frame back.
        tgcalls::Av1DecodeFailure failure = _decoder->lastFailure();
        if (tgcalls::CallsRuntimeSwitches::incomingVideoDropped()) {
            failure = tgcalls::Av1DecodeFailure::NeedsKeyframe;
        }
        if (_policy.noteResult(failure)) {
            RTC_LOG(LS_WARNING) << "TGRTCVideoDecoderAV1: VideoToolbox failed, continuing on dav1d";
            if ([self startSoftwareDecoderCounted]) {
                _decoder.reset();
            }
        }
        // An error makes WebRTC ask the sender for a keyframe, which carries the sequence header (and, after a
        // switch, is what dav1d starts from).
        return WEBRTC_VIDEO_CODEC_ERROR;
    }
    _policy.noteResult(tgcalls::Av1DecodeFailure::None);
    return WEBRTC_VIDEO_CODEC_OK;
}

- (void)setCallback:(RTCVideoDecoderCallback)callback {
    _callback = callback;
}

- (NSInteger)releaseDecoder {
    _decoder.reset();
    if (_software) {
        _software->Release();
        _software.reset();
    }
    _softwareSink.reset();
    [self releasePixelBufferPool];
    _callback = nil;
    return WEBRTC_VIDEO_CODEC_OK;
}

- (void)dealloc {
    _decoder.reset();
    _software.reset();
    [self releasePixelBufferPool];
}

- (NSString *)implementationName {
    return _software ? @"dav1d" : @"VideoToolboxAV1";
}

@end
