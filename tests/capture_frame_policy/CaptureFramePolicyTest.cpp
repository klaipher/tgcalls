#include "platform/darwin/CaptureFramePolicy.h"

#include <cstdio>

namespace {

int g_failures = 0;

#define CHECK_TRUE(cond)                                                  \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
            g_failures++;                                                 \
        }                                                                 \
    } while (0)

using namespace tgcalls;

const uint32_t k420f = 0x34323066;
const uint32_t k420v = 0x34323076;
const uint32_t kBGRA = 0x42475241;

// ---- frame plan ----

void TestPausedFramesAreDroppedBeforeAnyConversion() {
    CHECK_TRUE(planCameraFrame(true, false, false, k420f) == CaptureFramePlan::Drop);
    CHECK_TRUE(planCameraFrame(true, true, false, k420f) == CaptureFramePlan::Drop);
}

void TestSwitchOffKeepsTheI420Path() {
    CHECK_TRUE(planCameraFrame(false, false, false, k420f) == CaptureFramePlan::I420);
    CHECK_TRUE(planCameraFrame(false, false, false, k420v) == CaptureFramePlan::I420);
    CHECK_TRUE(planCameraFrame(false, false, false, kBGRA) == CaptureFramePlan::I420);
}

void TestNativeOnlyForBiPlanar420() {
    CHECK_TRUE(planCameraFrame(false, true, false, k420f) == CaptureFramePlan::Native);
    CHECK_TRUE(planCameraFrame(false, true, false, k420v) == CaptureFramePlan::Native);
    // Anything else keeps the I420 path, which is what it did before.
    CHECK_TRUE(planCameraFrame(false, true, false, kBGRA) == CaptureFramePlan::I420);
}

void TestLatchedFailureFallsBackToI420() {
    CHECK_TRUE(planCameraFrame(false, true, true, k420f) == CaptureFramePlan::I420);
}

// ---- buffer starvation monitor ----

void TestMonitorLatchesAfterRepeatedStarvation() {
    NativeCaptureHealth health;
    CHECK_TRUE(!health.failed());
    for (int i = 0; i < NativeCaptureHealth::kMaxStarvedFrames - 1; i++) {
        CHECK_TRUE(!health.onFrameDropped(true, 1000 + i * 10));
    }
    CHECK_TRUE(health.onFrameDropped(true, 1100));
    CHECK_TRUE(health.failed());
    // Stays failed.
    CHECK_TRUE(health.failed());
}

void TestMonitorIgnoresOtherDropReasons() {
    NativeCaptureHealth health;
    for (int i = 0; i < 100; i++) {
        CHECK_TRUE(!health.onFrameDropped(false, i * 10));
    }
    CHECK_TRUE(!health.failed());
}

void TestMonitorForgetsOldStarvation() {
    NativeCaptureHealth health;
    // Isolated drops, far apart, never add up.
    for (int i = 0; i < 50; i++) {
        CHECK_TRUE(!health.onFrameDropped(true, i * (NativeCaptureHealth::kWindowMs + 1)));
    }
    CHECK_TRUE(!health.failed());
}

// ---- fps ----

void TestCaptureFpsFollowsTheAdapterWhenSupported() {
    CHECK_TRUE(chooseCaptureFps(25, 30, 1.0, 30.0) == 25);
    CHECK_TRUE(chooseCaptureFps(25, 30, 15.0, 30.0) == 25);
}

void TestCaptureFpsFallsBackToTheCurrentRate() {
    // Range cannot go that low: keep what was configured.
    CHECK_TRUE(chooseCaptureFps(25, 30, 30.0, 30.0) == 30);
    CHECK_TRUE(chooseCaptureFps(25, 30, 1.0, 24.0) == 30);
    // A target above the current rate never raises it.
    CHECK_TRUE(chooseCaptureFps(60, 30, 1.0, 120.0) == 30);
}

// With an aspect crop the I420 path copies the cropped region into a new buffer (today's behaviour). The
// native path must not: that buffer is not IOSurface-backed and costs an allocation and a CPU copy per
// frame, and the encoder would copy it again. The crop travels with the frame instead and the encoder
// crops once, into its own IOSurface pool.
void TestNativePathCropsInTheEncoderNotInTheCapturer() {
    CHECK_TRUE(planCameraCrop(CaptureFramePlan::Native, true) == CameraCropStrategy::LeaveToEncoder);
    CHECK_TRUE(planCameraCrop(CaptureFramePlan::Native, false) == CameraCropStrategy::None);
}

void TestI420PathKeepsItsCropCopy() {
    CHECK_TRUE(planCameraCrop(CaptureFramePlan::I420, true) == CameraCropStrategy::CopyToNewBuffer);
    CHECK_TRUE(planCameraCrop(CaptureFramePlan::I420, false) == CameraCropStrategy::None);
}

void TestDroppedFramesAreNeverCropped() {
    CHECK_TRUE(planCameraCrop(CaptureFramePlan::Drop, true) == CameraCropStrategy::None);
}

// ---- direct screen share ----

void TestDirectScreenShareOffKeepsTheI420Path() {
    CHECK_TRUE(planScreenFrame(false, k420f, true, 0) == ScreenFramePlan::I420);
}

void TestDirectScreenShareOnlyForFullRangeNv12() {
    CHECK_TRUE(planScreenFrame(true, k420f, true, 0) == ScreenFramePlan::Direct);
    // ReplayKit's screen pictures are 420f. 420v comes from the live-story camera, which uses the same external
    // capturer and must not follow a screen-share switch.
    CHECK_TRUE(planScreenFrame(true, k420v, true, 0) == ScreenFramePlan::I420);
    CHECK_TRUE(planScreenFrame(true, kBGRA, true, 0) == ScreenFramePlan::I420);
}

// Past the limit, or without an IOSurface to wrap, the picture is copied in its own format: the source's buffer is
// let go at once, and the range the encoder signals does not change in the middle of a share.
void TestDirectScreenShareCopiesInTheSameFormatInsteadOfHoldingMore() {
    CHECK_TRUE(planScreenFrame(true, k420f, true, kMaxHeldScreenFrames - 1) == ScreenFramePlan::Direct);
    CHECK_TRUE(planScreenFrame(true, k420f, true, kMaxHeldScreenFrames) == ScreenFramePlan::Copy);
    CHECK_TRUE(planScreenFrame(true, k420f, false, 0) == ScreenFramePlan::Copy);
}

} // namespace

int main() {
    TestDirectScreenShareOffKeepsTheI420Path();
    TestDirectScreenShareOnlyForFullRangeNv12();
    TestDirectScreenShareCopiesInTheSameFormatInsteadOfHoldingMore();
    TestNativePathCropsInTheEncoderNotInTheCapturer();
    TestI420PathKeepsItsCropCopy();
    TestDroppedFramesAreNeverCropped();
    TestPausedFramesAreDroppedBeforeAnyConversion();
    TestSwitchOffKeepsTheI420Path();
    TestNativeOnlyForBiPlanar420();
    TestLatchedFailureFallsBackToI420();
    TestMonitorLatchesAfterRepeatedStarvation();
    TestMonitorIgnoresOtherDropReasons();
    TestMonitorForgetsOldStarvation();
    TestCaptureFpsFollowsTheAdapterWhenSupported();
    TestCaptureFpsFallsBackToTheCurrentRate();

    if (g_failures != 0) {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
