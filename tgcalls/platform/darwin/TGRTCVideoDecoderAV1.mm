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

#include "av1/Av1DecoderFallbackPolicy.h"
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
    std::unique_ptr<webrtc::VideoDecoder> _software;
    std::unique_ptr<SoftwareSink> _softwareSink;
    int _numberOfCores;
    RTCVideoDecoderCallback _callback;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _numberOfCores = 1;
    }
    return self;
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
        id<RTCVideoFrameBuffer> buffer = webrtc::NativeToObjCVideoFrameBuffer(frame.video_frame_buffer());
        if (!buffer) {
            return;
        }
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
        if (_policy.noteResult(_decoder->lastFailure())) {
            RTC_LOG(LS_WARNING) << "TGRTCVideoDecoderAV1: VideoToolbox failed, continuing on dav1d";
            if ([self startSoftwareDecoder]) {
                _decoder.reset();
            } else {
                RTC_LOG(LS_ERROR) << "TGRTCVideoDecoderAV1: dav1d could not start, staying on VideoToolbox";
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
    _callback = nil;
    return WEBRTC_VIDEO_CODEC_OK;
}

- (void)dealloc {
    _decoder.reset();
    _software.reset();
}

- (NSString *)implementationName {
    return _software ? @"dav1d" : @"VideoToolboxAV1";
}

@end
