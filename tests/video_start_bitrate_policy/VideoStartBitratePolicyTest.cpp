#include "VideoStartBitratePolicy.h"

#include <cstdio>
#include <optional>

namespace {

int g_failures = 0;

#define CHECK_TRUE(cond)                                                  \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
            g_failures++;                                                 \
        }                                                                 \
    } while (0)

using namespace tgcalls::startbitrate;

// WebRTC's initial frame dropper (VideoStreamEncoder::DropDueToSize) drops every frame larger than 640x480 while
// the encoder target is under 500 kbps, and larger than 320x240 under 300 kbps.
constexpr int kWebRtcVgaDropThresholdBps = 500 * 1000;
// RTP/UDP/IP and SRTP overhead of the audio stream on top of its codec rate (generous).
constexpr int kAudioOverheadAllowanceBps = 20 * 1000;

// The estimate that collapsed during an audio-only phase (tester log, Nov 5: "Current BWE 90844", then the encoder
// started at "SetStartBitrate 43018" and dropped 720p to 180p) is raised to the camera floor.
void TestCollapsedEstimateIsRaisedToTheCameraFloor() {
    const std::optional<int> start = startBitrateForOutgoingVideo(90844, false);
    CHECK_TRUE(start.has_value());
    CHECK_TRUE(start.value_or(0) == kCameraStartBitrateBps);
}

// WebRTC's default start (300 kbps, a call that starts with the camera on) still drops 720p to 360p; raised too.
void TestDefaultStartIsRaisedToTheCameraFloor() {
    CHECK_TRUE(startBitrateForOutgoingVideo(300000, false).value_or(0) == kCameraStartBitrateBps);
}

// No estimate yet (the transport is not up, Call::GetStats reports 0) or a nonsense value: start at the floor.
void TestMissingEstimateStartsAtTheFloor() {
    CHECK_TRUE(startBitrateForOutgoingVideo(0, false).value_or(0) == kCameraStartBitrateBps);
    CHECK_TRUE(startBitrateForOutgoingVideo(-1, false).value_or(0) == kCameraStartBitrateBps);
    CHECK_TRUE(startBitrateForOutgoingVideo(0, true).value_or(0) == kScreencastStartBitrateBps);
}

// A healthy estimate is never reset: setting a start bitrate restarts bandwidth estimation from that value, so a
// 3 Mbps estimate must not be pulled down to the floor.
void TestHealthyEstimateIsLeftAlone() {
    CHECK_TRUE(!startBitrateForOutgoingVideo(kCameraStartBitrateBps, false).has_value());
    CHECK_TRUE(!startBitrateForOutgoingVideo(1988000, false).has_value());
    CHECK_TRUE(!startBitrateForOutgoingVideo(3069090, false).has_value());
    CHECK_TRUE(!startBitrateForOutgoingVideo(kScreencastStartBitrateBps, true).has_value());
    CHECK_TRUE(!startBitrateForOutgoingVideo(5000000, true).has_value());
}

// The result is never below the current estimate: the policy only raises.
void TestNeverLowersTheEstimate() {
    for (int estimate = -1000; estimate <= 4000000; estimate += 1000) {
        for (bool isScreencast : {false, true}) {
            const std::optional<int> start = startBitrateForOutgoingVideo(estimate, isScreencast);
            if (start.has_value()) {
                CHECK_TRUE(start.value_or(0) > estimate);
                CHECK_TRUE(start.value_or(0) == startFloorBps(isScreencast));
            } else {
                CHECK_TRUE(estimate >= startFloorBps(isScreencast));
            }
        }
    }
}

void TestScreencastUsesTheLegacyScreenFloor() {
    // MediaManager (2.7.7/5.0.0) starts a screen share at 700 kbps.
    CHECK_TRUE(kScreencastStartBitrateBps == 700 * 1000);
    CHECK_TRUE(startFloorBps(true) == kScreencastStartBitrateBps);
    CHECK_TRUE(startFloorBps(false) == kCameraStartBitrateBps);
    CHECK_TRUE(startBitrateForOutgoingVideo(650000, true).value_or(0) == kScreencastStartBitrateBps);
    CHECK_TRUE(!startBitrateForOutgoingVideo(650000, false).has_value());
}

// The floor is for the whole call: after the audio stream takes its share, the camera encoder must still get at
// least the 500 kbps that lets a 720p frame through the initial frame dropper.
void TestCameraFloorClearsTheInitialFrameDropperAfterAudio() {
    CHECK_TRUE(kCameraStartBitrateBps - kOutgoingAudioMaxBitrateBps - kAudioOverheadAllowanceBps >= kWebRtcVgaDropThresholdBps);
}

// The floor fits under the camera channel's own cap, so the encoder can actually use it.
void TestCameraFloorIsBelowTheCameraCap() {
    CHECK_TRUE(kCameraStartBitrateBps < kOutgoingCameraMaxBitrateBps);
    CHECK_TRUE(kOutgoingAudioMaxBitrateBps == 32 * 1024);
    CHECK_TRUE(kOutgoingCameraMaxBitrateBps == 1000 * 1024);
}

} // namespace

int main() {
    TestCollapsedEstimateIsRaisedToTheCameraFloor();
    TestDefaultStartIsRaisedToTheCameraFloor();
    TestMissingEstimateStartsAtTheFloor();
    TestHealthyEstimateIsLeftAlone();
    TestNeverLowersTheEstimate();
    TestScreencastUsesTheLegacyScreenFloor();
    TestCameraFloorClearsTheInitialFrameDropperAfterAudio();
    TestCameraFloorIsBelowTheCameraCap();
    if (g_failures != 0) {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("video_start_bitrate_policy: all tests passed\n");
    return 0;
}
