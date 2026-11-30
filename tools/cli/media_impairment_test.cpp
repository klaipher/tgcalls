// Host tests for the CLI testbench's pure units: tools/cli/media_impairment (loss, burst loss,
// bandwidth cap, delay and jitter with a seeded generator) and tools/cli/quality_report (the stats
// report parser and the QUALITY lines). Run: tests/media_impairment/run.sh, or the Bazel cc_test
// //submodules/TgVoipWebrtc/tgcalls/tools/cli:media_impairment_test.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "media_impairment.h"
#include "quality_report.h"

using namespace tgcalls_cli;

static int failures = 0;

static void expect(bool condition, const char *name) {
    fprintf(stderr, "%s: %s\n", condition ? "ok" : "FAIL", name);
    if (!condition) {
        failures++;
    }
}

static const uint8_t kRtp[] = {0x80, 0x6f, 0x00, 0x01};
static const uint8_t kRtcp[] = {0x80, 0xc8, 0x00, 0x06};
static const uint8_t kStun[] = {0x00, 0x01, 0x00, 0x00};
static const uint8_t kDtls[] = {0x17, 0xfe, 0xfd};
static const uint8_t kOther[] = {0xf3, 0x11};

struct LossStats {
    double lossRate = 0.0;
    double meanBurst = 0.0;
};

static LossStats measureLoss(ImpairmentStageConfig config, uint64_t seed, int packets) {
    ImpairmentStage stage(config, seed);
    int lost = 0;
    int bursts = 0;
    bool previousLost = false;
    for (int i = 0; i < packets; i++) {
        const bool isLost = stage.process(int64_t(i) * 20000, 100).verdict == PacketVerdict::DroppedLoss;
        if (isLost) {
            lost++;
            if (!previousLost) {
                bursts++;
            }
        }
        previousLost = isLost;
    }
    LossStats stats;
    stats.lossRate = double(lost) / packets;
    stats.meanBurst = bursts > 0 ? double(lost) / bursts : 0.0;
    return stats;
}

static void testRngIsDeterministic() {
    ImpairmentRng a(42), b(42), c(43);
    bool same = true;
    bool differs = false;
    for (int i = 0; i < 1000; i++) {
        const uint64_t va = a.next();
        same = same && va == b.next();
        differs = differs || va != c.next();
    }
    expect(same, "the same seed gives the same sequence");
    expect(differs, "another seed gives another sequence");
    ImpairmentRng d(7);
    bool inRange = true;
    for (int i = 0; i < 100000; i++) {
        const double u = d.uniform();
        inRange = inRange && u >= 0.0 && u < 1.0;
    }
    expect(inRange, "uniform() stays in [0, 1)");
}

static void testInactiveStagePassesThrough() {
    ImpairmentStage stage(ImpairmentStageConfig(), 1);
    bool allDelivered = true;
    for (int i = 0; i < 1000; i++) {
        const auto decision = stage.process(int64_t(i) * 1000, 1200);
        allDelivered = allDelivered && decision.verdict == PacketVerdict::Deliver && decision.deliverAtUs == int64_t(i) * 1000;
    }
    expect(allDelivered, "a stage with nothing set delivers every packet at once");
    expect(!ImpairmentStageConfig().isActive(), "a default config is inactive");
}

static void testBernoulliLoss() {
    ImpairmentStageConfig config;
    config.lossRate = 0.15;
    const auto stats = measureLoss(config, 1234, 200000);
    expect(std::fabs(stats.lossRate - 0.15) < 0.005, "independent loss averages the configured 15%");
    // Independent loss: bursts are geometric with mean 1 / (1 - p) = 1.18.
    expect(std::fabs(stats.meanBurst - 1.0 / 0.85) < 0.03, "independent loss has the geometric burst length");

    config.lossRate = 0.0;
    expect(measureLoss(config, 1, 10000).lossRate == 0.0, "0% loses nothing");
    config.lossRate = 1.0;
    expect(measureLoss(config, 1, 10000).lossRate == 1.0, "100% loses everything");
}

static void testBurstLoss() {
    ImpairmentStageConfig config;
    config.lossRate = 0.10;
    config.burstLength = 4.0;
    const auto stats = measureLoss(config, 99, 400000);
    expect(std::fabs(stats.lossRate - 0.10) < 0.01, "burst loss keeps the configured 10% average");
    expect(std::fabs(stats.meanBurst - 4.0) < 0.2, "burst loss has the configured mean burst of 4 packets");

    config.lossRate = 0.30;
    config.burstLength = 3.0;
    const auto heavy = measureLoss(config, 5, 400000);
    expect(std::fabs(heavy.lossRate - 0.30) < 0.015, "burst loss keeps a 30% average");
    expect(std::fabs(heavy.meanBurst - 3.0) < 0.2, "burst loss at 30% keeps the mean burst of 3");
}

static void testSeedReproducesThePattern() {
    ImpairmentStageConfig config;
    config.lossRate = 0.2;
    config.burstLength = 2.5;
    config.jitterMs = 30;
    ImpairmentStage a(config, 77), b(config, 77);
    bool same = true;
    for (int i = 0; i < 5000; i++) {
        const auto da = a.process(int64_t(i) * 10000, 300);
        const auto db = b.process(int64_t(i) * 10000, 300);
        same = same && da.verdict == db.verdict && da.deliverAtUs == db.deliverAtUs;
    }
    expect(same, "the same seed reproduces drops and delays exactly");
}

static void testBandwidthQueueAndTailDrop() {
    ImpairmentStageConfig config;
    config.bandwidthBps = 300000;
    config.queueLimitMs = 250;
    ImpairmentStage stage(config, 1);
    // 1000-byte datagrams + 28 bytes of IP/UDP = 8224 bits = 27414 us each at 300 kbit/s.
    const int64_t transmitUs = (int64_t(1028) * 8 * 1000000 + 300000 - 1) / 300000;
    std::vector<PacketDecision> decisions;
    for (int i = 0; i < 20; i++) {
        decisions.push_back(stage.process(0, 1000));
    }
    expect(decisions[0].verdict == PacketVerdict::Deliver && decisions[0].deliverAtUs == transmitUs,
           "the first packet of a burst leaves after its serialization time");
    expect(decisions[1].deliverAtUs == 2 * transmitUs, "the second waits for the first");
    int delivered = 0;
    int dropped = 0;
    for (const auto &decision : decisions) {
        if (decision.verdict == PacketVerdict::Deliver) {
            delivered++;
        } else if (decision.verdict == PacketVerdict::DroppedQueue) {
            dropped++;
        }
    }
    // Queue wait allowed up to 250 ms: packets 0..9 start by 9 * 27.4 = 246.7 ms; the 11th would wait 274 ms.
    expect(delivered == 10 && dropped == 10, "a burst beyond the 250 ms queue is tail-dropped");

    // Offered load under the cap: no drop, only the serialization delay.
    ImpairmentStage light(config, 1);
    bool allDelivered = true;
    bool delayIsTransmitOnly = true;
    for (int i = 0; i < 1000; i++) {
        const int64_t now = int64_t(i) * 40000; // 1000 bytes every 40 ms = 205 kbit/s
        const auto decision = light.process(now, 1000);
        allDelivered = allDelivered && decision.verdict == PacketVerdict::Deliver;
        delayIsTransmitOnly = delayIsTransmitOnly && decision.deliverAtUs == now + transmitUs;
    }
    expect(allDelivered, "load under the cap is never dropped");
    expect(delayIsTransmitOnly, "load under the cap only pays serialization delay");

    // Sustained overload: the delivered rate converges on the cap.
    ImpairmentStage over(config, 1);
    int64_t deliveredBits = 0;
    int64_t lastDeliver = 0;
    for (int i = 0; i < 5000; i++) {
        const int64_t now = int64_t(i) * 10000; // 1000 bytes every 10 ms = 822 kbit/s offered
        const auto decision = over.process(now, 1000);
        if (decision.verdict == PacketVerdict::Deliver) {
            deliveredBits += 1028 * 8;
            lastDeliver = decision.deliverAtUs;
        }
    }
    const double rate = double(deliveredBits) * 1e6 / double(lastDeliver);
    expect(std::fabs(rate - 300000.0) < 3000.0, "an overloaded cap delivers at the configured rate");
}

static void testDelayAndJitterNeverReorder() {
    ImpairmentStageConfig config;
    config.delayMs = 50;
    config.jitterMs = 40;
    ImpairmentStage stage(config, 3);
    bool inOrder = true;
    bool inWindow = true;
    int64_t previous = 0;
    double sumDelay = 0;
    const int count = 20000;
    for (int i = 0; i < count; i++) {
        const int64_t now = int64_t(i) * 20000;
        const auto decision = stage.process(now, 160);
        inOrder = inOrder && decision.deliverAtUs >= previous;
        previous = decision.deliverAtUs;
        const int64_t delay = decision.deliverAtUs - now;
        inWindow = inWindow && delay >= 50000 && delay <= 90000;
        sumDelay += double(delay);
    }
    expect(inOrder, "jitter never reorders packets");
    expect(inWindow, "delay stays within delay..delay+jitter when packets are spaced wider than the jitter");
    const double meanMs = sumDelay / count / 1000.0;
    expect(std::fabs(meanMs - 70.0) < 1.0, "mean delay is delay + jitter / 2");
}

static void testPathComposesStages() {
    ImpairmentStageConfig uplink;
    uplink.lossRate = 0.10;
    uplink.delayMs = 20;
    ImpairmentStageConfig downlink;
    downlink.lossRate = 0.10;
    downlink.delayMs = 30;
    ImpairmentPath path({uplink, downlink}, 11, false);
    expect(path.isActive(), "a path with an active stage is active");
    int delivered = 0;
    bool delaysAdd = true;
    const int count = 100000;
    for (int i = 0; i < count; i++) {
        const int64_t now = int64_t(i) * 20000;
        const auto decision = path.process(now, kRtp, sizeof(kRtp));
        if (decision.verdict == PacketVerdict::Deliver) {
            delivered++;
            delaysAdd = delaysAdd && decision.deliverAtUs == now + 50000;
        }
    }
    // Two independent 10% legs: 1 - 0.9 * 0.9 = 19% end to end.
    const double loss = 1.0 - double(delivered) / count;
    expect(std::fabs(loss - 0.19) < 0.006, "two lossy legs compound to 19%");
    expect(delaysAdd, "the legs' delays add up");
    const auto &counters = path.counters();
    expect(counters.packets == uint64_t(count) && counters.delivered == uint64_t(delivered), "the counters see every packet");
    expect(counters.droppedLoss == uint64_t(count - delivered) && counters.droppedQueue == 0, "drops are counted by cause");
    expect(counters.perClass[int(PacketClass::Rtp)] == uint64_t(count), "the counters split by packet class");

    ImpairmentPath idle({ImpairmentStageConfig(), ImpairmentStageConfig()}, 1, false);
    expect(!idle.isActive(), "a path of inactive stages is inactive");
}

static void testRtpOnlyScope() {
    ImpairmentStageConfig dropAll;
    dropAll.lossRate = 1.0;
    ImpairmentPath path({dropAll}, 1, true);
    expect(path.process(0, kStun, sizeof(kStun)).verdict == PacketVerdict::Deliver, "rtp-only scope lets STUN through");
    expect(path.process(0, kDtls, sizeof(kDtls)).verdict == PacketVerdict::Deliver, "rtp-only scope lets DTLS through");
    expect(path.process(0, kRtp, sizeof(kRtp)).verdict == PacketVerdict::DroppedLoss, "rtp-only scope impairs RTP");
    expect(path.process(0, kRtcp, sizeof(kRtcp)).verdict == PacketVerdict::DroppedLoss, "rtp-only scope impairs RTCP");
    expect(path.counters().passedUnimpaired == 2, "rtp-only scope counts what it let through");

    ImpairmentPath all({dropAll}, 1, false);
    expect(all.process(0, kStun, sizeof(kStun)).verdict == PacketVerdict::DroppedLoss, "the default scope impairs STUN too");
}

static void testClassify() {
    expect(classifyPacket(kRtp, sizeof(kRtp)) == PacketClass::Rtp, "RTP is recognised");
    expect(classifyPacket(kRtcp, sizeof(kRtcp)) == PacketClass::Rtcp, "RTCP is recognised");
    expect(classifyPacket(kStun, sizeof(kStun)) == PacketClass::Stun, "STUN is recognised");
    expect(classifyPacket(kDtls, sizeof(kDtls)) == PacketClass::Dtls, "DTLS is recognised");
    expect(classifyPacket(kOther, sizeof(kOther)) == PacketClass::Other, "anything else is other");
    expect(classifyPacket(nullptr, 0) == PacketClass::Other, "an empty datagram is other");
}

static void testParsers() {
    double rate = -1;
    expect(parseLossRate("0.15", &rate) && std::fabs(rate - 0.15) < 1e-12, "0.15 parses as 15%");
    expect(parseLossRate("30%", &rate) && std::fabs(rate - 0.30) < 1e-12, "30% parses as 0.30");
    expect(parseLossRate("0", &rate) && rate == 0.0, "0 parses");
    expect(!parseLossRate("1.5", &rate), "a rate above 1 is refused");
    expect(!parseLossRate("abc", &rate), "garbage is refused");
    expect(!parseLossRate("", &rate), "an empty rate is refused");
    int64_t bps = -1;
    expect(parseBandwidth("300000", &bps) && bps == 300000, "plain bps parses");
    expect(parseBandwidth("300k", &bps) && bps == 300000, "300k parses");
    expect(parseBandwidth("300kbps", &bps) && bps == 300000, "300kbps parses");
    expect(parseBandwidth("1.5M", &bps) && bps == 1500000, "1.5M parses");
    expect(parseBandwidth("0", &bps) && bps == 0, "0 means unlimited");
    expect(!parseBandwidth("fast", &bps), "garbage bandwidth is refused");
    expect(!parseBandwidth("-5", &bps), "negative bandwidth is refused");
}

static void testQualityReportFromPeerConnectionShape() {
    // The shape RTCStatsReport::ToJson() produces (14.0.0, 11.0.0) and InstanceV2Impl mirrors.
    const std::string json = R"([
        {"type":"codec","id":"c1","timestamp":1,"mimeType":"audio/opus"},
        {"type":"inbound-rtp","id":"ia","timestamp":1,"kind":"audio","packetsReceived":900,"packetsLost":100,
         "bytesReceived":45000,"totalSamplesReceived":480000,"concealedSamples":24000,"silentConcealedSamples":480,
         "concealmentEvents":30,"jitterBufferDelay":48000.0,"jitterBufferEmittedCount":480000,"jitter":0.004,
         "insertedSamplesForDeceleration":960,"removedSamplesForAcceleration":1920,"fecPacketsReceived":12},
        {"type":"outbound-rtp","id":"oa","timestamp":1,"kind":"audio","bytesSent":40000,"packetsSent":500,"targetBitrate":32000},
        {"type":"inbound-rtp","id":"iv","timestamp":1,"kind":"video","packetsReceived":2000,"packetsLost":20,
         "bytesReceived":500000,"framesReceived":290,"framesDecoded":280,"keyFramesDecoded":2,"framesDropped":3,
         "freezeCount":1,"totalFreezesDuration":0.4,"frameWidth":1280,"frameHeight":720,"framesPerSecond":29,
         "qpSum":8400,"nackCount":5,"pliCount":1},
        {"type":"inbound-rtp","id":"iv2","timestamp":1,"kind":"video","packetsReceived":0,"framesDecoded":0}
    ])";
    SideQuality q;
    expect(parseQualityStats(json, &q), "a stats array parses");
    expect(q.hasAudio && q.hasAudioSend && q.hasVideo && !q.hasVideoSend, "audio in/out and video in are found");
    expect(q.concealedSamples == 24000 && q.totalSamplesReceived == 480000, "NetEq concealment counters are read");
    expect(q.frameWidth == 1280 && q.qpSum == 8400, "resolution and QP come from the stream that decoded frames");
    const auto lines = formatQualityLines("caller", q, 10.0);
    auto find = [&](const char *prefix) -> std::string {
        for (const auto &l : lines) {
            if (l.rfind(prefix, 0) == 0) {
                return l;
            }
        }
        return std::string();
    };
    const std::string neteq = find("QUALITY caller audio-neteq ");
    expect(neteq.find("concealed_ratio=0.0500") != std::string::npos, "concealed ratio is concealed / total");
    expect(neteq.find("concealment_events=30") != std::string::npos, "concealment events are printed");
    const std::string jitter = find("QUALITY caller audio-jitter ");
    expect(jitter.find("jitter_buffer_ms=100.0") != std::string::npos, "jitter buffer delay is delay / emitted");
    expect(jitter.find("jitter_ms=4.0") != std::string::npos, "jitter is printed in ms");
    const std::string rtp = find("QUALITY caller audio-rtp ");
    expect(rtp.find("loss_pct=10.00") != std::string::npos, "audio loss is lost / (received + lost)");
    const std::string bitrate = find("QUALITY caller audio-bitrate ");
    expect(bitrate.find("recv_kbps=36.0") != std::string::npos && bitrate.find("send_kbps=32.0") != std::string::npos
           && bitrate.find("target_kbps=32.0") != std::string::npos, "audio bitrates divide by the media time");
    const std::string video = find("QUALITY caller video ");
    expect(video.find("fps_avg=28.0") != std::string::npos && video.find("resolution=1280x720") != std::string::npos
           && video.find("qp_avg=30.0") != std::string::npos && video.find("freezes=1") != std::string::npos,
           "the video line has frame rate, resolution, QP and freezes");
    expect(!find("QUALITY caller video-rtp ").empty(), "a video-rtp line is printed");
}

static void testQualityReportEmptyAndInvalid() {
    SideQuality q;
    expect(parseQualityStats("[]", &q) && !q.hasAudio && !q.hasVideo, "an empty report parses with no streams");
    const auto lines = formatQualityLines("callee", q, 5.0);
    bool hasNa = false;
    for (const auto &l : lines) {
        hasNa = hasNa || l == "QUALITY callee audio-neteq concealed_ratio=NA";
    }
    expect(hasNa, "a side without audio says NA rather than 0");
    expect(!parseQualityStats("not json", &q), "garbage is refused");
    expect(!parseQualityStats("{}", &q), "an object is refused (the report is an array)");
}

static void testSteadyWindow() {
    SideQuality start;
    start.hasAudio = true;
    start.totalSamplesReceived = 96000;
    start.concealedSamples = 20000; // start-up silence
    start.concealmentEvents = 1;
    start.audioPacketsReceived = 40;
    start.jitterBufferDelaySeconds = 4800.0;
    start.jitterBufferEmittedCount = 96000;
    start.audioBytesReceived = 7500;
    SideQuality end = start;
    end.totalSamplesReceived = 96000 + 480000;
    end.concealedSamples = 20000 + 4800;
    end.concealmentEvents = 1 + 6;
    end.audioPacketsReceived = 40 + 180;
    end.audioPacketsLost = 20;
    end.jitterBufferDelaySeconds = 4800.0 + 28800.0;
    end.jitterBufferEmittedCount = 96000 + 480000;
    end.audioBytesReceived = 7500 + 37500;
    const auto window = diffQuality(end, start);
    expect(window.concealedSamples == 4800 && window.totalSamplesReceived == 480000, "the window subtracts the start-up counters");
    const auto lines = formatSteadyLines("callee", window, 10.0);
    expect(!lines.empty() && lines[0].find("QUALITY callee audio-steady window_s=10.00 concealed_ratio=0.0100 concealment_events=6 loss_pct=10.00 jitter_buffer_ms=60.0 recv_kbps=30.0") == 0,
           "the steady line reports the window only");
    SideQuality backwards = start;
    backwards.concealedSamples = 10;
    expect(diffQuality(backwards, start).concealedSamples == 0, "a counter that went backwards (stream replaced) clamps to 0");
}

int main() {
    testSteadyWindow();
    testRngIsDeterministic();
    testInactiveStagePassesThrough();
    testBernoulliLoss();
    testBurstLoss();
    testSeedReproducesThePattern();
    testBandwidthQueueAndTailDrop();
    testDelayAndJitterNeverReorder();
    testPathComposesStages();
    testRtpOnlyScope();
    testClassify();
    testParsers();
    testQualityReportFromPeerConnectionShape();
    testQualityReportEmptyAndInvalid();
    if (failures > 0) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    fprintf(stderr, "all media impairment tests passed\n");
    return 0;
}
