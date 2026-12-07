#import <Foundation/Foundation.h>
#import <CoreVideo/CoreVideo.h>
#import "ScreenCaptureKitConfiguration.h"

static int failures = 0;

static void expect(BOOL condition, NSString *name) {
    fprintf(stderr, "%s: %s\n", condition ? "ok" : "FAIL", name.UTF8String);
    if (!condition) {
        failures++;
    }
}

int main() {
    @autoreleasepool {
        CVPixelBufferRef untaggedFrame = NULL;
        CVPixelBufferCreate(kCFAllocatorDefault, 64, 64, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, NULL, &untaggedFrame);
        TGScreenCaptureTagFrame(untaggedFrame);
        CFTypeRef matrix = CVBufferCopyAttachment(untaggedFrame, kCVImageBufferYCbCrMatrixKey, NULL);
        expect(matrix != NULL && CFEqual(matrix, kCVImageBufferYCbCrMatrix_ITU_R_601_4), @"a captured frame without a matrix tag is tagged BT.601 before it reaches the encoder (Q5)");
        if (matrix != NULL) {
            CFRelease(matrix);
        }
        CVPixelBufferRef taggedFrame = NULL;
        CVPixelBufferCreate(kCFAllocatorDefault, 64, 64, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, NULL, &taggedFrame);
        CVBufferSetAttachment(taggedFrame, kCVImageBufferYCbCrMatrixKey, kCVImageBufferYCbCrMatrix_ITU_R_709_2, kCVAttachmentMode_ShouldPropagate);
        TGScreenCaptureTagFrame(taggedFrame);
        matrix = CVBufferCopyAttachment(taggedFrame, kCVImageBufferYCbCrMatrixKey, NULL);
        expect(matrix != NULL && CFEqual(matrix, kCVImageBufferYCbCrMatrix_ITU_R_709_2), @"a tag set by ScreenCaptureKit is kept");
        if (matrix != NULL) {
            CFRelease(matrix);
        }
        CVPixelBufferRelease(untaggedFrame);
        CVPixelBufferRelease(taggedFrame);
    }
    return failures == 0 ? 0 : 1;
}
