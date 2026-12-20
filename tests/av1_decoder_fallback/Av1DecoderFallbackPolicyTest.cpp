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

void TestRepeatedSessionFailuresSwitchOnlyAtTheThreshold() {
    Av1DecoderFallbackPolicy policy;
    for (int i = 0; i < Av1DecoderFallbackPolicy::kMaxConsecutiveSessionFailures - 1; i++) {
        CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::Session));
    }
    CHECK_TRUE(!policy.switched());
    CHECK_TRUE(policy.noteResult(Av1DecodeFailure::Session));
    CHECK_TRUE(policy.switched());
}

void TestABackgroundInvalidSessionDoesNotSwitch() {
    // An invalid session after a background trip, then a rebuilt session that decodes: stays on VideoToolbox, however
    // often it happens over a long call.
    Av1DecoderFallbackPolicy policy;
    for (int trip = 0; trip < 10; trip++) {
        CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::Session));
        CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::Session));
        CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::NeedsKeyframe));
        CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::None));
    }
    CHECK_TRUE(!policy.switched());
}

void TestTheSwitchHappensOnce() {
    Av1DecoderFallbackPolicy policy;
    CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::Session));
    CHECK_TRUE(!policy.noteResult(Av1DecodeFailure::Session));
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
    TestRepeatedSessionFailuresSwitchOnlyAtTheThreshold();
    TestABackgroundInvalidSessionDoesNotSwitch();
    TestTheSwitchHappensOnce();
    if (g_failures == 0) {
        std::printf("av1_decoder_fallback tests passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
