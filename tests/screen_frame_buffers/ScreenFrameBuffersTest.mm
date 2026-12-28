// Host test of platform/darwin/ScreenFrameBuffers.h: a captured picture counts as held for as long as anything,
// VideoToolbox included, keeps the pixel buffer that was sent in its place.

#include "platform/darwin/ScreenFrameBuffers.h"

#include <VideoToolbox/VideoToolbox.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK_TRUE(condition)                                                       \
    do {                                                                            \
        if (!(condition)) {                                                         \
            std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition);      \
            std::exit(1);                                                           \
        }                                                                           \
    } while (0)

namespace {

using tgcalls::DirectScreenFrames;

CVPixelBufferRef makePicture(OSType format, bool ioSurface, int width = 642, int height = 1398) {
    NSDictionary *attributes = ioSurface ? @{ (NSString *)kCVPixelBufferIOSurfacePropertiesKey: @{} } : @{};
    CVPixelBufferRef buffer = nullptr;
    CHECK_TRUE(CVPixelBufferCreate(nullptr, width, height, format, (__bridge CFDictionaryRef)attributes, &buffer) == kCVReturnSuccess);
    CVPixelBufferLockBaseAddress(buffer, 0);
    for (size_t plane = 0; plane < CVPixelBufferGetPlaneCount(buffer); plane++) {
        uint8_t *base = (uint8_t *)CVPixelBufferGetBaseAddressOfPlane(buffer, plane);
        const size_t stride = CVPixelBufferGetBytesPerRowOfPlane(buffer, plane);
        const size_t rowSize = CVPixelBufferGetWidthOfPlane(buffer, plane) * (plane == 0 ? 1 : 2);
        for (size_t row = 0; row < CVPixelBufferGetHeightOfPlane(buffer, plane); row++) {
            for (size_t x = 0; x < rowSize; x++) {
                base[row * stride + x] = (uint8_t)(row * 3 + x + plane * 50);
            }
        }
    }
    CVPixelBufferUnlockBaseAddress(buffer, 0);
    CVBufferSetAttachment(buffer, kCVImageBufferYCbCrMatrixKey, kCVImageBufferYCbCrMatrix_ITU_R_709_2, kCVAttachmentMode_ShouldPropagate);
    return buffer;
}

bool samePicture(CVPixelBufferRef a, CVPixelBufferRef b) {
    CVPixelBufferLockBaseAddress(a, kCVPixelBufferLock_ReadOnly);
    CVPixelBufferLockBaseAddress(b, kCVPixelBufferLock_ReadOnly);
    bool same = CVPixelBufferGetWidth(a) == CVPixelBufferGetWidth(b) && CVPixelBufferGetHeight(a) == CVPixelBufferGetHeight(b)
        && CVPixelBufferGetPixelFormatType(a) == CVPixelBufferGetPixelFormatType(b);
    for (size_t plane = 0; same && plane < 2; plane++) {
        const uint8_t *baseA = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(a, plane);
        const uint8_t *baseB = (const uint8_t *)CVPixelBufferGetBaseAddressOfPlane(b, plane);
        const size_t rowSize = CVPixelBufferGetWidthOfPlane(a, plane) * (plane == 0 ? 1 : 2);
        for (size_t row = 0; same && row < CVPixelBufferGetHeightOfPlane(a, plane); row++) {
            same = std::memcmp(baseA + row * CVPixelBufferGetBytesPerRowOfPlane(a, plane), baseB + row * CVPixelBufferGetBytesPerRowOfPlane(b, plane), rowSize) == 0;
        }
    }
    CVPixelBufferUnlockBaseAddress(b, kCVPixelBufferLock_ReadOnly);
    CVPixelBufferUnlockBaseAddress(a, kCVPixelBufferLock_ReadOnly);
    return same;
}

bool hasMatrix709(CVPixelBufferRef buffer) {
    CFTypeRef value = CVBufferCopyAttachment(buffer, kCVImageBufferYCbCrMatrixKey, nullptr);
    const bool result = value != nullptr && CFEqual(value, kCVImageBufferYCbCrMatrix_ITU_R_709_2);
    if (value) {
        CFRelease(value);
    }
    return result;
}

void TestSwitchOffAndOtherFormatsTakeNothing() {
    CVPixelBufferRef full = makePicture(kCVPixelFormatType_420YpCbCr8BiPlanarFullRange, true);
    CVPixelBufferRef video = makePicture(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, true);
    DirectScreenFrames off(false);
    CHECK_TRUE(off.take(full) == nullptr);
    DirectScreenFrames on(true);
    CHECK_TRUE(on.take(video) == nullptr);
    CVPixelBufferRelease(full);
    CVPixelBufferRelease(video);
}

void TestWrapperSharesTheSurfaceAndCountsUntilItsLastHolder() {
    CVPixelBufferRef source = makePicture(kCVPixelFormatType_420YpCbCr8BiPlanarFullRange, true);
    DirectScreenFrames frames(true);
    @autoreleasepool {
        CVPixelBufferRef sent = frames.take(source);
        CHECK_TRUE(sent != nullptr && sent != source);
        CHECK_TRUE(CVPixelBufferGetIOSurface(sent) == CVPixelBufferGetIOSurface(source));
        CHECK_TRUE(hasMatrix709(sent));
        CHECK_TRUE(samePicture(source, sent));
        CHECK_TRUE(frames.held() == 1);
        const CFIndex sourceRetains = CFGetRetainCount(source);
        // A second holder, as a video sink or VideoToolbox is.
        CVPixelBufferRef holder = CVPixelBufferRetain(sent);
        CVPixelBufferRelease(sent);
        CHECK_TRUE(frames.held() == 1);
        CHECK_TRUE(CFGetRetainCount(source) == sourceRetains);
        CVPixelBufferRelease(holder);
        CHECK_TRUE(frames.held() == 0);
        // The captured buffer is let go with the wrapper, so its pool can use it again.
        CHECK_TRUE(CFGetRetainCount(source) == sourceRetains - 1);
    }
    CVPixelBufferRelease(source);
}

void TestPastTheLimitAndWithoutASurfaceThePictureIsCopied() {
    CVPixelBufferRef source = makePicture(kCVPixelFormatType_420YpCbCr8BiPlanarFullRange, true);
    CVPixelBufferRef plain = makePicture(kCVPixelFormatType_420YpCbCr8BiPlanarFullRange, false);
    DirectScreenFrames frames(true);
    CVPixelBufferRef held[tgcalls::kMaxHeldScreenFrames];
    for (int i = 0; i < tgcalls::kMaxHeldScreenFrames; i++) {
        held[i] = frames.take(source);
    }
    CHECK_TRUE(frames.held() == tgcalls::kMaxHeldScreenFrames);
    CVPixelBufferRef inputs[] = { source, plain };
    for (CVPixelBufferRef input : inputs) {
        CVPixelBufferRef copy = frames.take(input);
        CHECK_TRUE(copy != nullptr);
        CHECK_TRUE(CVPixelBufferGetIOSurface(copy) != nullptr);
        CHECK_TRUE(CVPixelBufferGetIOSurface(copy) != CVPixelBufferGetIOSurface(input));
        CHECK_TRUE(samePicture(input, copy));
        CHECK_TRUE(hasMatrix709(copy));
        CHECK_TRUE(frames.held() == tgcalls::kMaxHeldScreenFrames);
        CVPixelBufferRelease(copy);
    }
    for (int i = 0; i < tgcalls::kMaxHeldScreenFrames; i++) {
        CVPixelBufferRelease(held[i]);
    }
    CHECK_TRUE(frames.held() == 0);
    CVPixelBufferRelease(source);
    CVPixelBufferRelease(plain);
}

void ignoreEncoded(void *, void *, OSStatus, VTEncodeInfoFlags, CMSampleBufferRef) {
}

// The encoder keeps the picture after encode returns: the count follows it, and comes back to zero.
void TestCountFollowsVideoToolbox() {
    CVPixelBufferRef source = makePicture(kCVPixelFormatType_420YpCbCr8BiPlanarFullRange, true, 1290, 2796);
    DirectScreenFrames frames(true);
    VTCompressionSessionRef session = nullptr;
    CHECK_TRUE(VTCompressionSessionCreate(nullptr, 644, 1396, kCMVideoCodecType_H264, nullptr, nullptr, nullptr, ignoreEncoded, nullptr, &session) == noErr);
    int mostHeldAfterReturn = 0;
    for (int i = 0; i < 30; i++) {
        @autoreleasepool {
            CVPixelBufferRef sent = frames.take(source);
            CHECK_TRUE(sent != nullptr);
            CHECK_TRUE(VTCompressionSessionEncodeFrame(session, sent, CMTimeMake(i, 30), kCMTimeInvalid, nullptr, nullptr, nullptr) == noErr);
            CVPixelBufferRelease(sent);
            if (frames.held() > mostHeldAfterReturn) {
                mostHeldAfterReturn = frames.held();
            }
        }
    }
    VTCompressionSessionCompleteFrames(session, kCMTimeInvalid);
    VTCompressionSessionInvalidate(session);
    CFRelease(session);
    for (int i = 0; i < 100 && frames.held() != 0; i++) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, false);
    }
    std::printf("held by VideoToolbox after encode returned: up to %d, after the session: %d\n", mostHeldAfterReturn, frames.held());
    CHECK_TRUE(frames.held() == 0);
    CVPixelBufferRelease(source);
}

} // namespace

int main() {
    TestSwitchOffAndOtherFormatsTakeNothing();
    TestWrapperSharesTheSurfaceAndCountsUntilItsLastHolder();
    TestPastTheLimitAndWithoutASurfaceThePictureIsCopied();
    TestCountFollowsVideoToolbox();
    std::printf("ScreenFrameBuffers: all tests passed\n");
    return 0;
}
