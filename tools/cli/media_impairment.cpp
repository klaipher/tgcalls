#include "media_impairment.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace tgcalls_cli {

namespace {

// IPv4 + UDP header bytes a real link carries on top of each datagram.
constexpr int64_t kIpUdpOverheadBytes = 28;

uint64_t splitmix64(uint64_t &state) {
    uint64_t z = (state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

uint64_t rotl(uint64_t x, int k) {
    return (x << k) | (x >> (64 - k));
}

} // namespace

ImpairmentRng::ImpairmentRng(uint64_t seed) {
    uint64_t state = seed;
    for (auto &word : s_) {
        word = splitmix64(state);
    }
}

uint64_t ImpairmentRng::next() {
    const uint64_t result = rotl(s_[1] * 5, 7) * 9;
    const uint64_t t = s_[1] << 17;
    s_[2] ^= s_[0];
    s_[3] ^= s_[1];
    s_[1] ^= s_[2];
    s_[0] ^= s_[3];
    s_[2] ^= t;
    s_[3] = rotl(s_[3], 45);
    return result;
}

double ImpairmentRng::uniform() {
    return static_cast<double>(next() >> 11) * 0x1.0p-53;
}

bool ImpairmentStageConfig::isActive() const {
    return lossRate > 0.0 || bandwidthBps > 0 || delayMs > 0 || jitterMs > 0;
}

std::string ImpairmentStageConfig::describe() const {
    char buf[160];
    snprintf(buf, sizeof(buf), "loss=%.1f%% burst=%.1f bw=%lld delay=%dms jitter=%dms queue=%dms",
             lossRate * 100.0, burstLength > 1.0 ? burstLength : 1.0, (long long)bandwidthBps,
             delayMs, jitterMs, queueLimitMs);
    return buf;
}

ImpairmentStage::ImpairmentStage(ImpairmentStageConfig config, uint64_t seed) :
    config_(config), rng_(seed) {
}

bool ImpairmentStage::decideLoss() {
    const double p = config_.lossRate;
    if (p <= 0.0) {
        return false;
    }
    if (p >= 1.0) {
        return true;
    }
    if (config_.burstLength <= 1.0) {
        return rng_.uniform() < p;
    }
    // Gilbert model: leave the bad state with 1/L per packet (mean burst L), enter it so the
    // stationary share of bad-state packets is p.
    const double badToGood = 1.0 / config_.burstLength;
    const double goodToBad = std::min(1.0, p * badToGood / (1.0 - p));
    const double u = rng_.uniform();
    if (inBadState_) {
        if (u < badToGood) {
            inBadState_ = false;
        }
    } else {
        if (u < goodToBad) {
            inBadState_ = true;
        }
    }
    return inBadState_;
}

PacketDecision ImpairmentStage::process(int64_t nowUs, size_t payloadBytes) {
    PacketDecision decision;
    decision.deliverAtUs = nowUs;

    if (decideLoss()) {
        decision.verdict = PacketVerdict::DroppedLoss;
        return decision;
    }

    int64_t departUs = nowUs;
    if (config_.bandwidthBps > 0) {
        const int64_t startUs = std::max(nowUs, queueFreeAtUs_);
        if (startUs - nowUs > static_cast<int64_t>(config_.queueLimitMs) * 1000) {
            decision.verdict = PacketVerdict::DroppedQueue;
            return decision;
        }
        const int64_t bits = (static_cast<int64_t>(payloadBytes) + kIpUdpOverheadBytes) * 8;
        const int64_t transmitUs = (bits * 1000000 + config_.bandwidthBps - 1) / config_.bandwidthBps;
        departUs = startUs + transmitUs;
        queueFreeAtUs_ = departUs;
    }

    int64_t deliverUs = departUs + static_cast<int64_t>(config_.delayMs) * 1000;
    if (config_.jitterMs > 0) {
        deliverUs += static_cast<int64_t>(rng_.uniform() * config_.jitterMs * 1000.0);
    }
    // One queue: never overtake the previous packet.
    deliverUs = std::max(deliverUs, lastDeliverAtUs_);
    lastDeliverAtUs_ = deliverUs;

    decision.deliverAtUs = deliverUs;
    return decision;
}

PacketClass classifyPacket(const uint8_t *data, size_t size) {
    if (size == 0) {
        return PacketClass::Other;
    }
    const uint8_t b0 = data[0];
    if (b0 <= 3) {
        return PacketClass::Stun;
    }
    if (b0 >= 20 && b0 <= 63) {
        return PacketClass::Dtls;
    }
    if (b0 >= 128 && b0 <= 191 && size >= 2) {
        const uint8_t b1 = data[1];
        if (b1 >= 192 && b1 <= 223) {
            return PacketClass::Rtcp;
        }
        return PacketClass::Rtp;
    }
    return PacketClass::Other;
}

const char *packetClassName(PacketClass packetClass) {
    switch (packetClass) {
        case PacketClass::Stun: return "stun";
        case PacketClass::Dtls: return "dtls";
        case PacketClass::Rtp: return "rtp";
        case PacketClass::Rtcp: return "rtcp";
        case PacketClass::Other: return "other";
    }
    return "other";
}

ImpairmentPath::ImpairmentPath(std::vector<ImpairmentStageConfig> stages, uint64_t seed, bool rtpOnly) :
    rtpOnly_(rtpOnly) {
    uint64_t stageSeed = seed;
    for (const auto &config : stages) {
        // Each stage draws from its own stream, so turning one stage on does not shift the other's
        // loss pattern.
        stages_.emplace_back(config, splitmix64(stageSeed));
    }
}

bool ImpairmentPath::isActive() const {
    for (const auto &stage : stages_) {
        if (stage.config().isActive()) {
            return true;
        }
    }
    return false;
}

PacketDecision ImpairmentPath::process(int64_t nowUs, const uint8_t *data, size_t size) {
    const PacketClass packetClass = classifyPacket(data, size);
    const int classIndex = static_cast<int>(packetClass);
    counters_.packets++;
    counters_.bytes += size;
    counters_.perClass[classIndex]++;

    PacketDecision decision;
    decision.deliverAtUs = nowUs;
    if (rtpOnly_ && packetClass != PacketClass::Rtp && packetClass != PacketClass::Rtcp) {
        counters_.passedUnimpaired++;
        counters_.delivered++;
        return decision;
    }

    int64_t atUs = nowUs;
    for (auto &stage : stages_) {
        decision = stage.process(atUs, size);
        if (decision.verdict != PacketVerdict::Deliver) {
            if (decision.verdict == PacketVerdict::DroppedLoss) {
                counters_.droppedLoss++;
            } else {
                counters_.droppedQueue++;
            }
            counters_.perClassDropped[classIndex]++;
            return decision;
        }
        atUs = decision.deliverAtUs;
    }
    decision.deliverAtUs = atUs;
    counters_.delivered++;
    counters_.addedDelayUsSum += atUs - nowUs;
    return decision;
}

bool parseLossRate(const std::string &text, double *out) {
    if (text.empty()) {
        return false;
    }
    std::string number = text;
    bool percent = false;
    if (number.back() == '%') {
        percent = true;
        number.pop_back();
    }
    char *end = nullptr;
    const double value = strtod(number.c_str(), &end);
    if (end == number.c_str() || *end != '\0' || !std::isfinite(value)) {
        return false;
    }
    const double rate = percent ? value / 100.0 : value;
    if (rate < 0.0 || rate > 1.0) {
        return false;
    }
    *out = rate;
    return true;
}

bool parseBandwidth(const std::string &text, int64_t *out) {
    if (text.empty()) {
        return false;
    }
    std::string lower;
    for (char c : text) {
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (lower.size() > 3 && lower.compare(lower.size() - 3, 3, "bps") == 0) {
        lower.resize(lower.size() - 3);
    }
    double multiplier = 1.0;
    if (!lower.empty() && (lower.back() == 'k' || lower.back() == 'm')) {
        multiplier = lower.back() == 'k' ? 1000.0 : 1000000.0;
        lower.pop_back();
    }
    char *end = nullptr;
    const double value = strtod(lower.c_str(), &end);
    if (end == lower.c_str() || *end != '\0' || !std::isfinite(value) || value < 0.0) {
        return false;
    }
    const double bps = value * multiplier;
    if (bps > 1e12) {
        return false;
    }
    *out = static_cast<int64_t>(std::llround(bps));
    return true;
}

} // namespace tgcalls_cli
