// Quality numbers for the CLI testbench: parses an engine's stats report (the JSON array that
// Instance::collectMediaStatsForTesting hands back, in WebRTC's RTCStats field names) into one
// side's audio and video counters, and formats them as greppable lines:
//   QUALITY <side> <family> key=value key=value ...
// Pure (json11 only), so tests/media_impairment covers it on the host.
#pragma once

#include <string>
#include <vector>

namespace tgcalls_cli {

struct SideQuality {
    bool hasAudio = false;
    double audioPacketsReceived = 0;
    double audioPacketsLost = 0;
    double audioBytesReceived = 0;
    double audioFecPacketsReceived = 0;
    double totalSamplesReceived = 0;
    double concealedSamples = 0;
    double silentConcealedSamples = 0;
    double concealmentEvents = 0;
    double insertedSamplesForDeceleration = 0;
    double removedSamplesForAcceleration = 0;
    double jitterBufferDelaySeconds = 0;
    double jitterBufferEmittedCount = 0;
    double jitterSeconds = 0;
    double totalSamplesDuration = 0;

    bool hasAudioSend = false;
    double audioBytesSent = 0;
    double audioPacketsSent = 0;
    double audioTargetBitrate = 0;

    bool hasVideo = false;
    double videoPacketsReceived = 0;
    double videoPacketsLost = 0;
    double videoBytesReceived = 0;
    double framesReceived = 0;
    double framesDecoded = 0;
    double keyFramesDecoded = 0;
    double framesDropped = 0;
    double freezeCount = 0;
    double totalFreezesDuration = 0;
    double frameWidth = 0;
    double frameHeight = 0;
    double framesPerSecond = 0;
    double qpSum = -1;
    double nackCount = 0;
    double pliCount = 0;

    bool hasVideoSend = false;
    double videoBytesSent = 0;
    double framesEncoded = 0;
    double sendFrameWidth = 0;
    double sendFrameHeight = 0;
};

// Returns false when the text is not a JSON array of stats objects. An empty array parses (the
// engine has no streams yet) and leaves hasAudio/hasVideo false.
bool parseQualityStats(const std::string &json, SideQuality *out);

// mediaSeconds: how long media could flow (run time since the call was established); bitrates and
// the average frame rate divide by it.
std::vector<std::string> formatQualityLines(const std::string &side, const SideQuality &quality, double mediaSeconds);

// The counters accumulated between two reports of the same side (`end` minus `start`): the
// steady part of a call, without the start-up silence NetEq conceals before the first packet.
// Gauges (resolution, frame rate, QP sum's average base) come from `end`.
SideQuality diffQuality(const SideQuality &end, const SideQuality &start);

// "QUALITY <side> audio-steady ..." / "video-steady ...": the window's concealment, loss, jitter
// buffer and bitrate, and its frame rate and freezes.
std::vector<std::string> formatSteadyLines(const std::string &side, const SideQuality &window, double windowSeconds);

} // namespace tgcalls_cli
