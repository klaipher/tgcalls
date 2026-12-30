#include "BroadcastAudioClock.h"

#include <chrono>
#include <ctime>

// Unchecked pointer and length use does not build here (BroadcastSpan.h turns a C pair into a span).
#pragma clang diagnostic error "-Wunsafe-buffer-usage"

namespace broadcast_audio {

int64_t defaultClockMicroseconds() {
#if defined(__APPLE__)
    return (int64_t)(clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1000);
#else
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}

} // namespace broadcast_audio
