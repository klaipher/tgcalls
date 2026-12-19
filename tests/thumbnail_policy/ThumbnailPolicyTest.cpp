#include "platform/darwin/ThumbnailCapturePolicy.h"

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

using namespace tgcalls::thumbnailpolicy;

void TestTilesAreScreenshotsAndThePreviewIsAStream() {
    CHECK_TRUE(modeForFps(0.5) == Mode::Screenshot);
    CHECK_TRUE(modeForFps(2.0) == Mode::Screenshot);
    CHECK_TRUE(modeForFps(24.0) == Mode::Stream);
    CHECK_TRUE(modeForFps(25.0) == Mode::Stream);
}

void TestTileAtTwiceTheTileSize() {
    // 135x90 tile on a Retina screen: up to 270x180 pixels, aspect kept.
    const auto size = captureSize(2560, 1440, 135, 90);
    CHECK_TRUE(size.valid());
    CHECK_TRUE(size.width <= 270 && size.height <= 180);
    CHECK_TRUE(size.width % 4 == 0 && size.height % 4 == 0);
    // 16:9 content in a 3:2 tile is bound by the width.
    CHECK_TRUE(size.width == 268);
    CHECK_TRUE(size.height == 148);
}

void TestFiveKDisplayNeverExceedsTheTile() {
    const auto size = captureSize(5120, 2880, 135, 90);
    CHECK_TRUE(size.valid());
    CHECK_TRUE(size.width <= 135 * kTileBackingScale);
    CHECK_TRUE(size.height <= 90 * kTileBackingScale);
    // the full 5K frame (about 59 MB in BGRA) is never requested
    CHECK_TRUE(static_cast<long long>(size.width) * size.height * 4 < 1000000);
}

void TestSmallWindowIsNotUpscaled() {
    const auto size = captureSize(100, 60, 135, 90);
    CHECK_TRUE(size.valid());
    CHECK_TRUE(size.width == 100 && size.height == 60);
}

void TestTallWindowIsBoundByTheHeight() {
    const auto size = captureSize(400, 2000, 135, 90);
    CHECK_TRUE(size.valid());
    CHECK_TRUE(size.height <= 180);
    CHECK_TRUE(size.width < size.height);
}

void TestZeroSizedWindowIsAnErrorNotACrash() {
    CHECK_TRUE(!captureSize(0, 0, 135, 90).valid());
    CHECK_TRUE(!captureSize(0, 500, 135, 90).valid());
    CHECK_TRUE(!captureSize(500, 0, 135, 90).valid());
    CHECK_TRUE(!captureSize(-5, 500, 135, 90).valid());
    CHECK_TRUE(!captureSize(500, 500, 0, 90).valid());
    CHECK_TRUE(!captureSize(500, 500, 135, 0).valid());
    CHECK_TRUE(!captureSize(500, 500, 135, 90, 0).valid());
}

void TestSliverWindowCollapsesToAnError() {
    // 1 pixel high: the result would be below 4 after rounding, so it is reported rather than sent as a sliver.
    CHECK_TRUE(!captureSize(5000, 1, 135, 90).valid());
}

void TestHugeContentDoesNotOverflow() {
    const auto size = captureSize(2000000000, 2000000000, 135, 90);
    CHECK_TRUE(size.valid());
    CHECK_TRUE(size.width <= 270 && size.height <= 180);
}

void TestOneRequestInFlight() {
    InFlightGate gate;
    CHECK_TRUE(gate.tryBegin());
    CHECK_TRUE(!gate.tryBegin());
    CHECK_TRUE(gate.inFlight());
    gate.end();
    CHECK_TRUE(!gate.inFlight());
    CHECK_TRUE(gate.tryBegin());
}

void TestMissingSourceReportsOnce() {
    FatalOnce fatal;
    CHECK_TRUE(fatal.report());
    CHECK_TRUE(!fatal.report());
    CHECK_TRUE(!fatal.report());
    CHECK_TRUE(fatal.reported());
}

void TestAStaleContentListIsRefreshedBeforeTheSourceCountsAsMissing() {
    CHECK_TRUE(shouldRefreshContentBeforeGivingUp(false, false));
    CHECK_TRUE(!shouldRefreshContentBeforeGivingUp(false, true));
    CHECK_TRUE(!shouldRefreshContentBeforeGivingUp(true, false));
}

} // namespace

int main() {
    TestTilesAreScreenshotsAndThePreviewIsAStream();
    TestTileAtTwiceTheTileSize();
    TestFiveKDisplayNeverExceedsTheTile();
    TestSmallWindowIsNotUpscaled();
    TestTallWindowIsBoundByTheHeight();
    TestZeroSizedWindowIsAnErrorNotACrash();
    TestSliverWindowCollapsesToAnError();
    TestHugeContentDoesNotOverflow();
    TestOneRequestInFlight();
    TestMissingSourceReportsOnce();
    TestAStaleContentListIsRefreshedBeforeTheSourceCountsAsMissing();
    if (g_failures == 0) {
        std::printf("thumbnail_policy: all tests passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
