#include "platform/darwin/DesktopSharingFallbackPolicy.h"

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

using namespace tgcalls::sharingpolicy;

void TestACreatedCapturerIsUsedWhateverTheOldKeysSay() {
    for (int mask = 0; mask < 4; mask++) {
        const bool disableKey = (mask & 1) != 0;
        const bool legacyKey = (mask & 2) != 0;
        CHECK_TRUE(decide(true, disableKey, legacyKey) == Decision::UseScreenCaptureKit);
    }
}

void TestAFailedCapturerIsAFatalErrorNeverALegacyCapturer() {
    for (int mask = 0; mask < 4; mask++) {
        const bool disableKey = (mask & 1) != 0;
        const bool legacyKey = (mask & 2) != 0;
        CHECK_TRUE(decide(false, disableKey, legacyKey) == Decision::ReportFatalError);
    }
}

} // namespace

int main() {
    TestACreatedCapturerIsUsedWhateverTheOldKeysSay();
    TestAFailedCapturerIsAFatalErrorNeverALegacyCapturer();
    if (g_failures == 0) {
        std::printf("desktop_sharing_fallback: all tests passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
