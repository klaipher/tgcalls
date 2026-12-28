#ifndef TGRTCCVPIXELBUFFER_H
#define TGRTCCVPIXELBUFFER_H

#import "components/video_frame_buffer/RTCCVPixelBuffer.h"

@interface TGRTCCVPixelBuffer : RTCCVPixelBuffer

@property (nonatomic) bool shouldBeMirrored;
@property (nonatomic) int deviceRelativeVideoRotation;
// Direct screen share (CustomExternalCapturer): the frame may be the buffer scaled by a few pixels, so
// DarwinVideoTrackSource takes the adapter's crop back to buffer pixels.
@property (nonatomic) bool isDirectScreenFrame;

- (void)storeSampleBufferReference:(CMSampleBufferRef _Nonnull)sampleBuffer;

@end

#endif
