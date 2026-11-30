// Media impairment model for the tgcalls CLI testbench: the pure decisions (random and burst loss,
// a bandwidth cap with a finite queue, added delay and jitter) applied to every UDP packet a side
// sends, with a seeded generator so a run and a test are reproducible. No WebRTC types here: the
// socket glue lives in impaired_network.{h,cpp}, the tests in tests/media_impairment.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace tgcalls_cli {

// A small deterministic generator (splitmix64 seeding xoshiro256**). std::mt19937 is
// deterministic too, but the std:: distributions are not portable across standard libraries, so
// the model draws its own uniform doubles and a test pins exact sequences.
class ImpairmentRng {
public:
    explicit ImpairmentRng(uint64_t seed);
    uint64_t next();
    // Uniform in [0, 1).
    double uniform();

private:
    uint64_t s_[4];
};

struct ImpairmentStageConfig {
    // Probability of losing a packet, 0..1. With burstLength > 1 this is the long-run average.
    double lossRate = 0.0;
    // Mean loss burst length in packets (a two-state Gilbert model: every packet in the bad state
    // is lost). <= 1 means independent (Bernoulli) loss.
    double burstLength = 0.0;
    // Bandwidth cap in bits per second (IP + UDP header included); 0 = unlimited.
    int64_t bandwidthBps = 0;
    // Longest queueing delay the cap may build before it drops (tail drop), in ms.
    int queueLimitMs = 250;
    // Fixed one-way delay added after the queue, in ms.
    int delayMs = 0;
    // Extra uniform random delay in [0, jitterMs] ms. Packets are never reordered: a packet leaves
    // no earlier than the one before it (what a single queue does), so jitter shows as delay
    // variation rather than reordering.
    int jitterMs = 0;

    bool isActive() const;
    std::string describe() const;
};

enum class PacketVerdict {
    Deliver,
    DroppedLoss,
    DroppedQueue,
};

struct PacketDecision {
    PacketVerdict verdict = PacketVerdict::Deliver;
    // When the packet reaches the far end, in the caller's clock (microseconds). Equal to the
    // arrival time when the stage adds nothing.
    int64_t deliverAtUs = 0;
};

// One leg of the path (a sender's uplink, or a receiver's downlink).
class ImpairmentStage {
public:
    ImpairmentStage(ImpairmentStageConfig config, uint64_t seed);

    PacketDecision process(int64_t nowUs, size_t payloadBytes);

    const ImpairmentStageConfig &config() const { return config_; }

private:
    bool decideLoss();

    ImpairmentStageConfig config_;
    ImpairmentRng rng_;
    bool inBadState_ = false;
    int64_t queueFreeAtUs_ = 0;
    int64_t lastDeliverAtUs_ = 0;
};

// Classes of datagrams the counters split (RFC 7983 first-byte ranges).
enum class PacketClass {
    Stun,    // 0..3
    Dtls,    // 20..63
    Rtp,     // 128..191 with an RTP payload type
    Rtcp,    // 128..191 with an RTCP packet type (192..223 in the second byte)
    Other,   // anything else: reflector-tagged, the 8.0/13.0 encrypted transport, TURN channels
};

PacketClass classifyPacket(const uint8_t *data, size_t size);
const char *packetClassName(PacketClass packetClass);

struct ImpairmentCounters {
    uint64_t packets = 0;
    uint64_t bytes = 0;
    uint64_t droppedLoss = 0;
    uint64_t droppedQueue = 0;
    uint64_t passedUnimpaired = 0; // out of scope (see ImpairmentPath::rtpOnly)
    uint64_t perClass[5] = {0, 0, 0, 0, 0};
    uint64_t perClassDropped[5] = {0, 0, 0, 0, 0};
    // Sum of the delay the path added to the delivered packets, for the mean.
    int64_t addedDelayUsSum = 0;
    uint64_t delivered = 0;
};

// One direction: the sender's uplink stage, then the receiver's downlink stage.
class ImpairmentPath {
public:
    ImpairmentPath(std::vector<ImpairmentStageConfig> stages, uint64_t seed, bool rtpOnly);

    PacketDecision process(int64_t nowUs, const uint8_t *data, size_t size);

    bool isActive() const;
    const ImpairmentCounters &counters() const { return counters_; }

private:
    std::vector<ImpairmentStage> stages_;
    bool rtpOnly_ = false;
    ImpairmentCounters counters_;
};

// Parses a decimal "0.15" or a percentage "15%" into 0..1. Returns false on garbage or out of range.
bool parseLossRate(const std::string &text, double *out);
// Parses "300000", "300k", "300kbps", "1.5m", "1.5mbps" into bits per second.
bool parseBandwidth(const std::string &text, int64_t *out);

} // namespace tgcalls_cli
