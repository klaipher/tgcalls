#ifndef TGCALLS_CALL_STATS_LINE_H
#define TGCALLS_CALL_STATS_LINE_H

// The compact quality line a 1:1 call (InstanceV2Impl) writes to its log every few seconds and once more when it ends
// (CALL-07): loss, jitter, round trip, concealment and the send estimate, the numbers the call logs lacked to judge
// 20 ms packets, deep PLC and DRED on real links. Header only so host tests can include it without WebRTC; the engine
// fills a CallStatsSample from stats WebRTC already keeps (no extra timer, no extra measurement).

#include <cstdint>
#include <cstdio>
#include <string>

namespace tgcalls {
namespace callstats {

// Every this many one-second stats ticks (CallSystemPolicy.h kStatsIntervalMs) one line is logged.
constexpr int kLogEveryTicks = 5;

struct CallStatsSample {
    // Incoming audio (VoiceReceiverInfo).
    bool hasReceive = false;
    int packetsReceived = 0;
    int packetsLost = 0;
    int jitterMs = 0;
    uint64_t totalSamples = 0;
    uint64_t concealedSamples = 0;
    uint64_t concealmentEvents = 0;
    // Outgoing audio (VoiceSenderInfo), loss as the remote reports it.
    bool hasSend = false;
    int sendPacketsLost = 0;
    float sendFractionLost = 0.0f;
    int64_t rttMs = 0;
    // Call::GetStats().send_bandwidth_bps.
    int sendBandwidthBps = 0;
};

// Percent of samples concealed between two samples (the whole call when previous is null), or -1 when no sample
// arrived in between.
inline double concealedPercent(const CallStatsSample &current, const CallStatsSample *previous) {
    const uint64_t baseTotal = previous ? previous->totalSamples : 0;
    const uint64_t baseConcealed = previous ? previous->concealedSamples : 0;
    if (current.totalSamples <= baseTotal || current.concealedSamples < baseConcealed) {
        return -1.0;
    }
    return 100.0 * double(current.concealedSamples - baseConcealed) / double(current.totalSamples - baseTotal);
}

inline void appendFormatted(std::string &line, const char *text, int length, size_t capacity) {
    if (length > 0 && (size_t)length < capacity) {
        line.append(text, (size_t)length);
    }
}

inline std::string formatCallStatsLine(const CallStatsSample &current, const CallStatsSample *previous, bool isFinal) {
    char buffer[384];
    std::string line;
    int length = std::snprintf(buffer, sizeof(buffer), "Call stats%s: bwe %d kbps", isFinal ? " (final)" : "", current.sendBandwidthBps / 1000);
    appendFormatted(line, buffer, length, sizeof(buffer));
    if (current.hasSend) {
        length = std::snprintf(buffer, sizeof(buffer), ", tx lost %d (%.1f%% last report) rtt %lld ms", current.sendPacketsLost, (double)current.sendFractionLost * 100.0, (long long)current.rttMs);
        appendFormatted(line, buffer, length, sizeof(buffer));
    }
    if (current.hasReceive) {
        const double concealedAll = concealedPercent(current, nullptr);
        const double concealedRecent = concealedPercent(current, previous);
        length = std::snprintf(buffer, sizeof(buffer), ", rx %d pkts lost %d jitter %d ms concealed %.1f%% (interval %.1f%%) events %llu", current.packetsReceived, current.packetsLost, current.jitterMs, concealedAll < 0.0 ? 0.0 : concealedAll, concealedRecent < 0.0 ? 0.0 : concealedRecent, (unsigned long long)current.concealmentEvents);
        appendFormatted(line, buffer, length, sizeof(buffer));
    }
    return line;
}

} // namespace callstats
} // namespace tgcalls

#endif
