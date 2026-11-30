// Media impairment for the CLI's p2p/reflector modes. Each side of the call gets its own
// tgcalls::Threads whose network thread runs an ImpairedSocketServer: a PhysicalSocketServer whose
// datagram sockets pass every outgoing packet (STUN, DTLS, SRTP/SRTCP, the reflector's tagged
// packets) through that direction's ImpairmentPath before it reaches the kernel. The engines take
// their socket factories from `threads->getNetworkThread()->socketserver()`, so nothing in the
// engine changes: the CLI installs the side's threads in StaticThreads::getThreads() just before
// it constructs that side's instance (every v2 engine reads it once, in its constructor).
#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

#include "StaticThreads.h"
#include "media_impairment.h"

namespace tgcalls_cli {

// One direction's model, shared by every socket of the sending side. Thread-safe: the network
// thread processes packets, the main thread reads the counters at the end.
class DirectionImpairment {
public:
    DirectionImpairment(std::string name, ImpairmentPath path);

    PacketDecision process(int64_t nowUs, const uint8_t *data, size_t size);
    ImpairmentCounters counters() const;
    const std::string &name() const { return name_; }
    bool isActive() const { return active_; }

private:
    const std::string name_;
    const bool active_;
    mutable std::mutex mutex_;
    ImpairmentPath path_;
};

// Threads like tgcalls' own pool entry, with the network thread's socket server impairing what this
// side sends. `impairment` may be null (the side then sends unimpaired, on its own threads).
std::shared_ptr<tgcalls::Threads> makeImpairedThreads(const std::string &name, std::shared_ptr<DirectionImpairment> impairment);

// "QUALITY <side> impairment ..." for the end-of-run report.
std::string formatImpairmentLine(const std::string &side, const DirectionImpairment &impairment);

} // namespace tgcalls_cli
