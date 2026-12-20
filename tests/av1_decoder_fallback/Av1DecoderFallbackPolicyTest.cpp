#include "av1/Av1DecoderFallbackPolicy.h"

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

using tgcalls::Av1DecodeFailure;
using tgcalls::Av1DecoderFallbackPolicy;

void TestThreeConsecutiveFrameFailuresSwitch() {
    Av1DecoderFallbackPolicy policy;
    CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::Frame));
    CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::Frame));
    CHECK_TRUE(policy.noteResult(Av1DecodeFailure::Frame));
    CHECK_TRUE(policy.switched());
}

void TestASuccessResetsTheCount() {
    Av1DecoderFallbackPolicy policy;
    CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::Frame));
    CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::Frame));
    CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::None));
    CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::Frame));
    CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::Frame));
    CHECK_TRUE(!policy.switched());
}

void TestAMissingKeyframeNeverCounts() {
    Av1DecoderFallbackPolicy policy;
    for (int i = 0; i < 20; i++) {
        CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::NeedsKeyframe));
    }
    CHECK_TRUE(!policy.switched());
    // And it does not reset a running count of real failures.
    CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::Frame));
    CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::NeedsKeyframe));
    CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::Frame));
    CHECK_TRUE(policy.noteResult(Av1DecodeFailure::Frame));
}

void TestASessionFailureSwitchesAtOnce() {
    Av1DecoderFallbackPolicy policy;
    CHECK_TRUE(policy.noteResult(Av1DecodeFailure::Session));
    CHECK_TRUE(policy.switched());
}

void TestTheSwitchHappensOnce() {
    Av1DecoderFallbackPolicy policy;
    CHECK_TRUE(policy.noteResult(Av1DecodeFailure::Session));
    CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::Session));
    CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::Frame));
    CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::None));
    CHECK_TRUE(policy.switched());
}

} // namespace

int main() {
    TestThreeConsecutiveFrameFailuresSwitch();
    TestASuccessResetsTheCount();
    TestAMissingKeyframeNeverCounts();
    TestASessionFailureSwitchesAtOnce();
    TestTheSwitchHappensOnce();
    if (g_failures == 0) {
        std::printf("av1_decoder_fallback tests passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
