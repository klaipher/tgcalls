#include "av1/Av1SoftwareDecoderSupport.h"

#include <cstdio>
#include <vector>

namespace {

int g_failures = 0;

#define CHECK_TRUE(cond)                                                  \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
            g_failures++;                                                 \
        }                                                                 \
    } while (0)

using tgcalls::Av1SoftwareStartBackoff;

void TestFirstAttemptIsImmediate() {
    Av1SoftwareStartBackoff backoff;
    CHECK_TRUE(backoff.mayAttempt(0));
}

void TestFailedStartWaitsBeforeTheNextAttempt() {
    Av1SoftwareStartBackoff backoff;
    CHECK_TRUE(!backoff.noteFailure(1000));
    CHECK_TRUE(!backoff.mayAttempt(1000));
    CHECK_TRUE(!backoff.mayAttempt(1499));
    CHECK_TRUE(backoff.mayAttempt(1500));
    CHECK_TRUE(!backoff.noteFailure(1500));
    CHECK_TRUE(!backoff.mayAttempt(2499));
    CHECK_TRUE(backoff.mayAttempt(2500));
}

void TestGivesUpAfterTheLastAttemptAndReportsItOnce() {
    Av1SoftwareStartBackoff backoff;
    CHECK_TRUE(!backoff.noteFailure(0));
    CHECK_TRUE(!backoff.noteFailure(10000));
    CHECK_TRUE(backoff.noteFailure(20000));
    CHECK_TRUE(backoff.gaveUp());
    CHECK_TRUE(!backoff.noteFailure(30000));
    CHECK_TRUE(!backoff.mayAttempt(1000000));
}

void TestEveryFrameDoesNotRetry() {
    Av1SoftwareStartBackoff backoff;
    int attempts = 0;
    for (int64_t now = 0; now < 60000; now += 33) {
        if (backoff.mayAttempt(now)) {
            attempts++;
            backoff.noteFailure(now);
        }
    }
    CHECK_TRUE(attempts == Av1SoftwareStartBackoff::kMaxAttempts);
}

void TestSuccessClearsTheFailures() {
    Av1SoftwareStartBackoff backoff;
    backoff.noteFailure(0);
    backoff.noteSuccess();
    CHECK_TRUE(backoff.mayAttempt(0));
    CHECK_TRUE(!backoff.gaveUp());
}

void TestDroppedVideoNeverStartsDav1dEvenWhenARetryIsDue() {
    Av1SoftwareStartBackoff backoff;
    // First start also waits while the incoming video is dropped (backgrounded without Picture in Picture).
    CHECK_TRUE(!backoff.mayAttempt(0, true));
    CHECK_TRUE(backoff.mayAttempt(0, false));
    // A retry that became due while the app was in the background does not run; it runs once video is shown again.
    backoff.noteFailure(1000);
    CHECK_TRUE(!backoff.mayAttempt(1000, false));
    CHECK_TRUE(!backoff.mayAttempt(5000, true));
    CHECK_TRUE(backoff.mayAttempt(5000, false));
    // Waiting while dropped spends no attempt.
    CHECK_TRUE(!backoff.gaveUp());
    // Giving up stays final in both states.
    backoff.noteFailure(5000);
    CHECK_TRUE(backoff.noteFailure(9000));
    CHECK_TRUE(!backoff.mayAttempt(99999, false));
    CHECK_TRUE(!backoff.mayAttempt(99999, true));
}

void TestRangeEndpoints() {
    CHECK_TRUE(tgcalls::Av1LimitedToFullLuma(16) == 0);
    CHECK_TRUE(tgcalls::Av1LimitedToFullLuma(235) == 255);
    CHECK_TRUE(tgcalls::Av1LimitedToFullLuma(0) == 0);
    CHECK_TRUE(tgcalls::Av1LimitedToFullLuma(255) == 255);
    CHECK_TRUE(tgcalls::Av1LimitedToFullChroma(128) == 128);
    CHECK_TRUE(tgcalls::Av1LimitedToFullChroma(16) == 0);
    CHECK_TRUE(tgcalls::Av1LimitedToFullChroma(240) == 255);
    CHECK_TRUE(tgcalls::Av1LimitedToFullChroma(0) == 0);
    CHECK_TRUE(tgcalls::Av1LimitedToFullChroma(255) == 255);
}

void TestRangeIsMonotonic() {
    for (int i = 1; i < 256; i++) {
        CHECK_TRUE(tgcalls::Av1LimitedToFullLuma(static_cast<uint8_t>(i)) >= tgcalls::Av1LimitedToFullLuma(static_cast<uint8_t>(i - 1)));
        CHECK_TRUE(tgcalls::Av1LimitedToFullChroma(static_cast<uint8_t>(i)) >= tgcalls::Av1LimitedToFullChroma(static_cast<uint8_t>(i - 1)));
    }
}

void TestPlaneExpansionHonoursStrideAndOddSizes() {
    // 5x3 picture: chroma is 3 pairs x 2 rows; strides leave padding bytes that must stay untouched.
    const int width = 5;
    const int height = 3;
    const int yStride = 8;
    const int uvStride = 8;
    std::vector<uint8_t> y(yStride * height, 77);
    std::vector<uint8_t> uv(uvStride * 2, 77);
    for (int row = 0; row < height; row++) {
        for (int x = 0; x < width; x++) {
            y[row * yStride + x] = (x % 2 == 0) ? 16 : 235;
        }
    }
    for (int row = 0; row < 2; row++) {
        for (int x = 0; x < 6; x++) {
            uv[row * uvStride + x] = (x % 2 == 0) ? 16 : 240;
        }
    }
    tgcalls::Av1ExpandNV12LimitedToFull(y.data(), yStride, uv.data(), uvStride, width, height);
    CHECK_TRUE(y[0] == 0 && y[1] == 255 && y[2 * yStride + 4] == 0);
    CHECK_TRUE(y[5] == 77 && y[7] == 77);
    CHECK_TRUE(uv[0] == 0 && uv[1] == 255 && uv[uvStride + 4] == 0);
    CHECK_TRUE(uv[6] == 77 && uv[7] == 77);
}

} // namespace

int main() {
    TestFirstAttemptIsImmediate();
    TestFailedStartWaitsBeforeTheNextAttempt();
    TestGivesUpAfterTheLastAttemptAndReportsItOnce();
    TestEveryFrameDoesNotRetry();
    TestSuccessClearsTheFailures();
    TestDroppedVideoNeverStartsDav1dEvenWhenARetryIsDue();
    TestRangeEndpoints();
    TestRangeIsMonotonic();
    TestPlaneExpansionHonoursStrideAndOddSizes();
    if (g_failures == 0) {
        std::printf("PASS\n");
    }
    return g_failures == 0 ? 0 : 1;
}
