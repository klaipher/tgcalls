#ifndef TGCALLS_VIDEO_START_BITRATE_POLICY_H
#define TGCALLS_VIDEO_START_BITRATE_POLICY_H

// Pure policy for the transport's start bitrate when a 1:1 call (InstanceV2Impl) starts sending video. Header only
// so host tests can include it without WebRTC. Nothing here is negotiated or sent on the wire.
//
// Why: while a call sends only audio, WebRTC's periodic ALR probes are capped at twice the audio allocation (about
// 72 kbps), and a probe result can pull a 2 Mbps estimate down to about 90 kbps. A camera turned on then starts its
// encoder at a few tens of kbps, and the initial frame dropper (VideoStreamEncoder::DropDueToSize: over 640x480
// is dropped under 500 kbps, over 320x240 under 300 kbps) cuts 720p down to 180p within 150 ms; the quality scaler
// takes seconds to climb back even after probing finds the real rate. WebRTC's default start (300 kbps) also drops
// 720p to 360p. Legacy MediaManager and GroupInstanceCustomImpl set a video start bitrate; InstanceV2Impl set none.
//
// Rule: only when outgoing video turns on (or its send channel is created for a capture that is on), and only
// raise. Setting a start bitrate restarts bandwidth estimation from that value, so it is never set on renegotiation
// and never when the estimate is already at or above the floor.

#include <optional>

namespace tgcalls {
namespace startbitrate {

// Per-channel caps InstanceV2Impl sets in adjustBitratePreferences.
constexpr int kOutgoingAudioMaxBitrateBps = 32 * 1024;
constexpr int kOutgoingCameraMaxBitrateBps = 1000 * 1024;

// Camera: after audio's share the encoder target stays above the 500 kbps that lets a 720p frame through the
// initial frame dropper. Screen: the start legacy MediaManager uses for a screen share.
constexpr int kCameraStartBitrateBps = 600 * 1000;
constexpr int kScreencastStartBitrateBps = 700 * 1000;

inline int startFloorBps(bool isScreencast) {
    return isScreencast ? kScreencastStartBitrateBps : kCameraStartBitrateBps;
}

// The start bitrate to give the transport when outgoing video starts, or nothing to leave the estimate as it is.
// currentEstimateBps is Call::GetStats().send_bandwidth_bps (0 before the transport has an estimate).
inline std::optional<int> startBitrateForOutgoingVideo(int currentEstimateBps, bool isScreencast) {
    const int floor = startFloorBps(isScreencast);
    if (currentEstimateBps >= floor) {
        return std::nullopt;
    }
    return floor;
}

} // namespace startbitrate
} // namespace tgcalls

#endif
