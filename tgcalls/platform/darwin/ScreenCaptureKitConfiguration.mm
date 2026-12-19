#import <TargetConditionals.h>
#if TARGET_OS_OSX

#import "ScreenCaptureKitConfiguration.h"

void TGScreenCaptureTagFrame(CVPixelBufferRef pixelBuffer) {
    CFTypeRef matrix = CVBufferCopyAttachment(pixelBuffer, kCVImageBufferYCbCrMatrixKey, NULL);
    if (matrix != NULL) {
        CFRelease(matrix);
        return;
    }
    CVBufferSetAttachment(pixelBuffer, kCVImageBufferYCbCrMatrixKey, kCVImageBufferYCbCrMatrix_ITU_R_601_4, kCVAttachmentMode_ShouldPropagate);
}

SCStreamConfiguration *TGScreenCaptureThumbnailConfiguration(size_t width, size_t height, BOOL showsCursor, double fps) {
    SCStreamConfiguration *configuration = [[SCStreamConfiguration alloc] init];
    configuration.width = width;
    configuration.height = height;
    configuration.pixelFormat = kCVPixelFormatType_32BGRA;
    configuration.colorSpaceName = kCGColorSpaceSRGB;
    configuration.showsCursor = showsCursor;
    configuration.queueDepth = 3;
    if (fps > 0.0) {
        // 0.5 fps is a 2 s interval; CMTime keeps the fraction.
        configuration.minimumFrameInterval = CMTimeMakeWithSeconds(1.0 / fps, 600);
    }
    return configuration;
}

#endif // TARGET_OS_OSX
