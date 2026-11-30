#include "quality_report.h"

#include <cstdio>

#include "third-party/json11.hpp"

namespace tgcalls_cli {

namespace {

double number(const json11::Json &object, const char *key, double fallback = 0.0) {
    const auto &value = object[key];
    return value.is_number() ? value.number_value() : fallback;
}

std::string format(const char *fmt, double a) {
    char buf[64];
    snprintf(buf, sizeof(buf), fmt, a);
    return buf;
}

std::string line(const std::string &side, const char *family, const std::vector<std::pair<const char *, std::string>> &fields) {
    std::string out = "QUALITY " + side + " " + family;
    for (const auto &field : fields) {
        out += " ";
        out += field.first;
        out += "=";
        out += field.second;
    }
    return out;
}

double ratio(double numerator, double denominator) {
    return denominator > 0.0 ? numerator / denominator : 0.0;
}

} // namespace

bool parseQualityStats(const std::string &json, SideQuality *out) {
    std::string error;
    const auto parsed = json11::Json::parse(json, error);
    if (!parsed.is_array()) {
        return false;
    }
    SideQuality quality;
    double bestVideoFrames = -1.0;
    for (const auto &stats : parsed.array_items()) {
        const std::string type = stats["type"].string_value();
        const std::string kind = stats["kind"].string_value();
        if (type == "inbound-rtp" && kind == "audio") {
            quality.hasAudio = true;
            quality.audioPacketsReceived += number(stats, "packetsReceived");
            quality.audioPacketsLost += number(stats, "packetsLost");
            quality.audioBytesReceived += number(stats, "bytesReceived");
            quality.audioFecPacketsReceived += number(stats, "fecPacketsReceived");
            quality.totalSamplesReceived += number(stats, "totalSamplesReceived");
            quality.concealedSamples += number(stats, "concealedSamples");
            quality.silentConcealedSamples += number(stats, "silentConcealedSamples");
            quality.concealmentEvents += number(stats, "concealmentEvents");
            quality.insertedSamplesForDeceleration += number(stats, "insertedSamplesForDeceleration");
            quality.removedSamplesForAcceleration += number(stats, "removedSamplesForAcceleration");
            quality.jitterBufferDelaySeconds += number(stats, "jitterBufferDelay");
            quality.jitterBufferEmittedCount += number(stats, "jitterBufferEmittedCount");
            quality.totalSamplesDuration += number(stats, "totalSamplesDuration");
            const double jitter = number(stats, "jitter");
            if (jitter > quality.jitterSeconds) {
                quality.jitterSeconds = jitter;
            }
        } else if (type == "outbound-rtp" && kind == "audio") {
            quality.hasAudioSend = true;
            quality.audioBytesSent += number(stats, "bytesSent");
            quality.audioPacketsSent += number(stats, "packetsSent");
            quality.audioTargetBitrate += number(stats, "targetBitrate");
        } else if (type == "inbound-rtp" && kind == "video") {
            quality.hasVideo = true;
            quality.videoPacketsReceived += number(stats, "packetsReceived");
            quality.videoPacketsLost += number(stats, "packetsLost");
            quality.videoBytesReceived += number(stats, "bytesReceived");
            quality.framesReceived += number(stats, "framesReceived");
            quality.framesDecoded += number(stats, "framesDecoded");
            quality.keyFramesDecoded += number(stats, "keyFramesDecoded");
            quality.framesDropped += number(stats, "framesDropped");
            quality.freezeCount += number(stats, "freezeCount");
            quality.totalFreezesDuration += number(stats, "totalFreezesDuration");
            quality.nackCount += number(stats, "nackCount");
            quality.pliCount += number(stats, "pliCount");
            const double decoded = number(stats, "framesDecoded");
            if (decoded > bestVideoFrames) {
                // Resolution, frame rate and QP describe the stream that carried the picture.
                bestVideoFrames = decoded;
                quality.frameWidth = number(stats, "frameWidth");
                quality.frameHeight = number(stats, "frameHeight");
                quality.framesPerSecond = number(stats, "framesPerSecond");
                quality.qpSum = number(stats, "qpSum", -1.0);
            }
        } else if (type == "outbound-rtp" && kind == "video") {
            quality.hasVideoSend = true;
            quality.videoBytesSent += number(stats, "bytesSent");
            quality.framesEncoded += number(stats, "framesEncoded");
            const double width = number(stats, "frameWidth");
            if (width > quality.sendFrameWidth) {
                quality.sendFrameWidth = width;
                quality.sendFrameHeight = number(stats, "frameHeight");
            }
        }
    }
    *out = quality;
    return true;
}

std::vector<std::string> formatQualityLines(const std::string &side, const SideQuality &q, double mediaSeconds) {
    std::vector<std::string> lines;
    const double kbpsDivisor = mediaSeconds > 0.0 ? mediaSeconds * 1000.0 : 0.0;
    auto kbps = [&](double bytes) {
        return format("%.1f", kbpsDivisor > 0.0 ? bytes * 8.0 / kbpsDivisor : 0.0);
    };

    if (q.hasAudio) {
        lines.push_back(line(side, "audio-neteq", {
            {"concealed_ratio", format("%.4f", ratio(q.concealedSamples, q.totalSamplesReceived))},
            {"concealed_samples", format("%.0f", q.concealedSamples)},
            {"total_samples", format("%.0f", q.totalSamplesReceived)},
            {"silent_concealed", format("%.0f", q.silentConcealedSamples)},
            {"concealment_events", format("%.0f", q.concealmentEvents)},
            {"accel_removed", format("%.0f", q.removedSamplesForAcceleration)},
            {"decel_inserted", format("%.0f", q.insertedSamplesForDeceleration)},
        }));
        lines.push_back(line(side, "audio-jitter", {
            {"jitter_buffer_ms", format("%.1f", ratio(q.jitterBufferDelaySeconds, q.jitterBufferEmittedCount) * 1000.0)},
            {"jitter_ms", format("%.1f", q.jitterSeconds * 1000.0)},
        }));
        lines.push_back(line(side, "audio-rtp", {
            {"packets_received", format("%.0f", q.audioPacketsReceived)},
            {"packets_lost", format("%.0f", q.audioPacketsLost)},
            {"loss_pct", format("%.2f", ratio(q.audioPacketsLost, q.audioPacketsReceived + q.audioPacketsLost) * 100.0)},
            {"fec_packets", format("%.0f", q.audioFecPacketsReceived)},
        }));
    } else {
        lines.push_back(line(side, "audio-neteq", {{"concealed_ratio", "NA"}}));
    }
    lines.push_back(line(side, "audio-bitrate", {
        {"recv_kbps", q.hasAudio ? kbps(q.audioBytesReceived) : std::string("NA")},
        {"send_kbps", q.hasAudioSend ? kbps(q.audioBytesSent) : std::string("NA")},
        {"target_kbps", q.audioTargetBitrate > 0.0 ? format("%.1f", q.audioTargetBitrate / 1000.0) : std::string("NA")},
    }));

    if (q.hasVideo) {
        char resolution[32];
        snprintf(resolution, sizeof(resolution), "%.0fx%.0f", q.frameWidth, q.frameHeight);
        lines.push_back(line(side, "video", {
            {"frames_received", format("%.0f", q.framesReceived)},
            {"frames_decoded", format("%.0f", q.framesDecoded)},
            {"frames_dropped", format("%.0f", q.framesDropped)},
            {"fps_avg", format("%.1f", mediaSeconds > 0.0 ? q.framesDecoded / mediaSeconds : 0.0)},
            {"fps_now", format("%.1f", q.framesPerSecond)},
            {"freezes", format("%.0f", q.freezeCount)},
            {"freeze_s", format("%.2f", q.totalFreezesDuration)},
            {"resolution", resolution},
            {"qp_avg", q.qpSum >= 0.0 && q.framesDecoded > 0.0 ? format("%.1f", q.qpSum / q.framesDecoded) : std::string("NA")},
            {"key_frames", format("%.0f", q.keyFramesDecoded)},
        }));
        lines.push_back(line(side, "video-rtp", {
            {"packets_received", format("%.0f", q.videoPacketsReceived)},
            {"packets_lost", format("%.0f", q.videoPacketsLost)},
            {"nacks", format("%.0f", q.nackCount)},
            {"plis", format("%.0f", q.pliCount)},
            {"recv_kbps", kbps(q.videoBytesReceived)},
            {"send_kbps", q.hasVideoSend ? kbps(q.videoBytesSent) : std::string("NA")},
        }));
    }
    return lines;
}

SideQuality diffQuality(const SideQuality &end, const SideQuality &start) {
    SideQuality d = end;
    auto sub = [](double a, double b) { return a >= b ? a - b : 0.0; };
    d.audioPacketsReceived = sub(end.audioPacketsReceived, start.audioPacketsReceived);
    d.audioPacketsLost = sub(end.audioPacketsLost, start.audioPacketsLost);
    d.audioBytesReceived = sub(end.audioBytesReceived, start.audioBytesReceived);
    d.audioFecPacketsReceived = sub(end.audioFecPacketsReceived, start.audioFecPacketsReceived);
    d.totalSamplesReceived = sub(end.totalSamplesReceived, start.totalSamplesReceived);
    d.concealedSamples = sub(end.concealedSamples, start.concealedSamples);
    d.silentConcealedSamples = sub(end.silentConcealedSamples, start.silentConcealedSamples);
    d.concealmentEvents = sub(end.concealmentEvents, start.concealmentEvents);
    d.insertedSamplesForDeceleration = sub(end.insertedSamplesForDeceleration, start.insertedSamplesForDeceleration);
    d.removedSamplesForAcceleration = sub(end.removedSamplesForAcceleration, start.removedSamplesForAcceleration);
    d.jitterBufferDelaySeconds = sub(end.jitterBufferDelaySeconds, start.jitterBufferDelaySeconds);
    d.jitterBufferEmittedCount = sub(end.jitterBufferEmittedCount, start.jitterBufferEmittedCount);
    d.totalSamplesDuration = sub(end.totalSamplesDuration, start.totalSamplesDuration);
    d.audioBytesSent = sub(end.audioBytesSent, start.audioBytesSent);
    d.audioPacketsSent = sub(end.audioPacketsSent, start.audioPacketsSent);
    d.videoPacketsReceived = sub(end.videoPacketsReceived, start.videoPacketsReceived);
    d.videoPacketsLost = sub(end.videoPacketsLost, start.videoPacketsLost);
    d.videoBytesReceived = sub(end.videoBytesReceived, start.videoBytesReceived);
    d.framesReceived = sub(end.framesReceived, start.framesReceived);
    d.framesDecoded = sub(end.framesDecoded, start.framesDecoded);
    d.keyFramesDecoded = sub(end.keyFramesDecoded, start.keyFramesDecoded);
    d.framesDropped = sub(end.framesDropped, start.framesDropped);
    d.freezeCount = sub(end.freezeCount, start.freezeCount);
    d.totalFreezesDuration = sub(end.totalFreezesDuration, start.totalFreezesDuration);
    d.nackCount = sub(end.nackCount, start.nackCount);
    d.pliCount = sub(end.pliCount, start.pliCount);
    if (end.qpSum >= 0.0 && start.qpSum >= 0.0) {
        d.qpSum = sub(end.qpSum, start.qpSum);
    }
    d.videoBytesSent = sub(end.videoBytesSent, start.videoBytesSent);
    d.framesEncoded = sub(end.framesEncoded, start.framesEncoded);
    return d;
}

std::vector<std::string> formatSteadyLines(const std::string &side, const SideQuality &w, double windowSeconds) {
    std::vector<std::string> lines;
    const double kbpsDivisor = windowSeconds > 0.0 ? windowSeconds * 1000.0 : 0.0;
    if (w.hasAudio) {
        lines.push_back(line(side, "audio-steady", {
            {"window_s", format("%.2f", windowSeconds)},
            {"concealed_ratio", format("%.4f", ratio(w.concealedSamples, w.totalSamplesReceived))},
            {"concealment_events", format("%.0f", w.concealmentEvents)},
            {"loss_pct", format("%.2f", ratio(w.audioPacketsLost, w.audioPacketsReceived + w.audioPacketsLost) * 100.0)},
            {"jitter_buffer_ms", format("%.1f", ratio(w.jitterBufferDelaySeconds, w.jitterBufferEmittedCount) * 1000.0)},
            {"recv_kbps", format("%.1f", kbpsDivisor > 0.0 ? w.audioBytesReceived * 8.0 / kbpsDivisor : 0.0)},
        }));
    } else {
        lines.push_back(line(side, "audio-steady", {{"concealed_ratio", "NA"}}));
    }
    if (w.hasVideo) {
        lines.push_back(line(side, "video-steady", {
            {"window_s", format("%.2f", windowSeconds)},
            {"frames_decoded", format("%.0f", w.framesDecoded)},
            {"fps_avg", format("%.1f", windowSeconds > 0.0 ? w.framesDecoded / windowSeconds : 0.0)},
            {"freezes", format("%.0f", w.freezeCount)},
            {"freeze_s", format("%.2f", w.totalFreezesDuration)},
            {"qp_avg", w.qpSum >= 0.0 && w.framesDecoded > 0.0 ? format("%.1f", w.qpSum / w.framesDecoded) : std::string("NA")},
            {"recv_kbps", format("%.1f", kbpsDivisor > 0.0 ? w.videoBytesReceived * 8.0 / kbpsDivisor : 0.0)},
        }));
    }
    return lines;
}

} // namespace tgcalls_cli
