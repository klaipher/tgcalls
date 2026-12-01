#include "impaired_network.h"

#include <cstdio>
#include <sys/socket.h>
#include <vector>

#include "api/task_queue/pending_task_safety_flag.h"
#include "api/units/time_delta.h"
#include "rtc_base/async_socket.h"
#include "rtc_base/physical_socket_server.h"
#include "rtc_base/socket_server.h"
#include "rtc_base/thread.h"
#include "rtc_base/time_utils.h"

namespace tgcalls_cli {

DirectionImpairment::DirectionImpairment(std::string name, ImpairmentPath path) :
    name_(std::move(name)), active_(path.isActive()), path_(std::move(path)) {
}

PacketDecision DirectionImpairment::process(int64_t nowUs, const uint8_t *data, size_t size) {
    std::lock_guard<std::mutex> lock(mutex_);
    return path_.process(nowUs, data, size);
}

ImpairmentCounters DirectionImpairment::counters() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return path_.counters();
}

namespace {

// A datagram socket that sends through the direction's model: dropped packets are reported as
// sent (the network lost them, not the socket), delayed ones go out from a task on the network
// thread at their delivery time. Everything else is the wrapped PhysicalSocket.
class ImpairedSocket final : public webrtc::AsyncSocketAdapter {
public:
    ImpairedSocket(webrtc::Socket *socket, std::shared_ptr<DirectionImpairment> impairment) :
        webrtc::AsyncSocketAdapter(socket), impairment_(std::move(impairment)) {
    }

    int Send(const void *pv, size_t cb) override {
        return impairedSend(pv, cb, nullptr);
    }

    int SendTo(const void *pv, size_t cb, const webrtc::SocketAddress &addr) override {
        return impairedSend(pv, cb, &addr);
    }

private:
    int impairedSend(const void *pv, size_t cb, const webrtc::SocketAddress *addr) {
        const int64_t nowUs = webrtc::TimeMicros();
        const auto decision = impairment_->process(nowUs, static_cast<const uint8_t *>(pv), cb);
        if (decision.verdict != PacketVerdict::Deliver) {
            return static_cast<int>(cb);
        }
        webrtc::Thread *thread = webrtc::Thread::Current();
        const int64_t delayUs = decision.deliverAtUs - nowUs;
        if (delayUs <= 0 || thread == nullptr) {
            return addr ? GetSocket()->SendTo(pv, cb, *addr) : GetSocket()->Send(pv, cb);
        }
        auto data = std::make_shared<std::vector<uint8_t>>(static_cast<const uint8_t *>(pv), static_cast<const uint8_t *>(pv) + cb);
        const bool hasAddress = addr != nullptr;
        const webrtc::SocketAddress address = addr ? *addr : webrtc::SocketAddress();
        thread->PostDelayedHighPrecisionTask(webrtc::SafeTask(safety_.flag(), [this, data, hasAddress, address]() {
            // A failure here (EWOULDBLOCK) is a loss on a real link too.
            if (hasAddress) {
                GetSocket()->SendTo(data->data(), data->size(), address);
            } else {
                GetSocket()->Send(data->data(), data->size());
            }
        }), webrtc::TimeDelta::Micros(delayUs));
        return static_cast<int>(cb);
    }

    const std::shared_ptr<DirectionImpairment> impairment_;
    webrtc::ScopedTaskSafety safety_;
};

class ImpairedSocketServer final : public webrtc::SocketServer {
public:
    explicit ImpairedSocketServer(std::shared_ptr<DirectionImpairment> impairment) :
        inner_(std::make_unique<webrtc::PhysicalSocketServer>()), impairment_(std::move(impairment)) {
    }

    webrtc::Socket *CreateSocket(int family, int type) override {
        webrtc::Socket *socket = inner_->CreateSocket(family, type);
        if (socket == nullptr || type != SOCK_DGRAM || !impairment_) {
            // TCP is left alone: the call's media runs on UDP here, and a TCP stream would need
            // its own model (in-order, retransmitted), not datagram loss.
            return socket;
        }
        return new ImpairedSocket(socket, impairment_);
    }

    void SetMessageQueue(webrtc::Thread *queue) override {
        inner_->SetMessageQueue(queue);
    }

    bool Wait(webrtc::TimeDelta max_wait_duration, bool process_io) override {
        return inner_->Wait(max_wait_duration, process_io);
    }

    void WakeUp() override {
        inner_->WakeUp();
    }

private:
    const std::unique_ptr<webrtc::PhysicalSocketServer> inner_;
    const std::shared_ptr<DirectionImpairment> impairment_;
};

class ImpairedThreads final : public tgcalls::Threads {
public:
    ImpairedThreads(const std::string &name, std::shared_ptr<DirectionImpairment> impairment) {
        media_ = start(webrtc::Thread::Create(), "cli-media-" + name);
        worker_ = start(webrtc::Thread::Create(), "cli-work-" + name);
        network_ = start(std::make_unique<webrtc::Thread>(std::make_unique<ImpairedSocketServer>(std::move(impairment))), "cli-net-" + name);
        // The same invoke permissions as tgcalls' own ThreadsImpl.
        media_->AllowInvokesToThread(worker_.get());
        media_->AllowInvokesToThread(network_.get());
        worker_->AllowInvokesToThread(network_.get());
    }

    webrtc::Thread *getNetworkThread() override { return network_.get(); }
    webrtc::Thread *getMediaThread() override { return media_.get(); }
    webrtc::Thread *getWorkerThread() override { return worker_.get(); }

private:
    static std::unique_ptr<webrtc::Thread> start(std::unique_ptr<webrtc::Thread> thread, const std::string &name) {
        thread->SetName(name, nullptr);
        thread->Start();
        return thread;
    }

    std::unique_ptr<webrtc::Thread> network_;
    std::unique_ptr<webrtc::Thread> media_;
    std::unique_ptr<webrtc::Thread> worker_;
};

} // namespace

std::shared_ptr<tgcalls::Threads> makeImpairedThreads(const std::string &name, std::shared_ptr<DirectionImpairment> impairment) {
    return std::make_shared<ImpairedThreads>(name, std::move(impairment));
}

std::string formatImpairmentLine(const std::string &side, const DirectionImpairment &impairment) {
    const auto c = impairment.counters();
    const double sent = static_cast<double>(c.packets);
    const double dropped = static_cast<double>(c.droppedLoss + c.droppedQueue);
    const uint64_t rtpPackets = c.perClass[static_cast<int>(PacketClass::Rtp)] + c.perClass[static_cast<int>(PacketClass::Rtcp)];
    const uint64_t rtpDropped = c.perClassDropped[static_cast<int>(PacketClass::Rtp)] + c.perClassDropped[static_cast<int>(PacketClass::Rtcp)];
    char buf[512];
    snprintf(buf, sizeof(buf),
             "QUALITY %s impairment-out packets=%llu dropped_loss=%llu dropped_queue=%llu drop_pct=%.2f "
             "mean_added_delay_ms=%.1f rtp_rtcp=%llu rtp_rtcp_dropped=%llu stun=%llu dtls=%llu other=%llu unimpaired=%llu",
             side.c_str(), (unsigned long long)c.packets, (unsigned long long)c.droppedLoss,
             (unsigned long long)c.droppedQueue, sent > 0 ? dropped * 100.0 / sent : 0.0,
             c.delivered > 0 ? static_cast<double>(c.addedDelayUsSum) / static_cast<double>(c.delivered) / 1000.0 : 0.0,
             (unsigned long long)rtpPackets, (unsigned long long)rtpDropped,
             (unsigned long long)c.perClass[static_cast<int>(PacketClass::Stun)],
             (unsigned long long)c.perClass[static_cast<int>(PacketClass::Dtls)],
             (unsigned long long)c.perClass[static_cast<int>(PacketClass::Other)],
             (unsigned long long)c.passedUnimpaired);
    return buf;
}

} // namespace tgcalls_cli
