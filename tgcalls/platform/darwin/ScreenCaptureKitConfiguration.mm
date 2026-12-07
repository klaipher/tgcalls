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

#endif // TARGET_OS_OSX
