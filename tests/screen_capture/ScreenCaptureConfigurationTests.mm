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
        SCStreamConfiguration *tile = TGScreenCaptureThumbnailConfiguration(268, 148, NO, 0.5);
        expect(tile.width == 268 && tile.height == 148, @"a tile asks ScreenCaptureKit for the tile size, not the display size");
        expect(tile.pixelFormat == kCVPixelFormatType_32BGRA, @"a tile is BGRA");
        expect(!tile.showsCursor, @"a tile without the mouse has no cursor");
        expect(tile.queueDepth == 3, @"a tile keeps a shallow queue");
        expect(fabs(CMTimeGetSeconds(tile.minimumFrameInterval) - 2.0) < 0.01, @"0.5 fps is a 2 second interval");
        SCStreamConfiguration *preview = TGScreenCaptureThumbnailConfiguration(640, 360, YES, 24.0);
        expect(preview.showsCursor, @"a preview with the mouse shows the cursor");
        expect(fabs(CMTimeGetSeconds(preview.minimumFrameInterval) - 1.0 / 24.0) < 0.001, @"24 fps stays 24 fps");
        SCStreamConfiguration *unpaced = TGScreenCaptureThumbnailConfiguration(64, 64, NO, 0.0);
        expect(unpaced.width == 64, @"a zero fps asks for no interval");
        CVPixelBufferRelease(untaggedFrame);
        CVPixelBufferRelease(taggedFrame);
    }
    return failures == 0 ? 0 : 1;
}
