// Testbench only (Instance::collectMediaStatsForTesting, read by tools/cli's quality report): the
// PeerConnection engines hand back WebRTC's own stats report as JSON. The apps never call it.
#ifndef TGCALLS_MEDIA_STATS_FOR_TESTING_H
#define TGCALLS_MEDIA_STATS_FOR_TESTING_H

#include <functional>
#include <string>
#include <utility>

#include "api/make_ref_counted.h"
#include "api/peer_connection_interface.h"
#include "api/stats/rtc_stats_collector_callback.h"
#include "api/stats/rtc_stats_report.h"

namespace tgcalls {

class MediaStatsCallbackForTesting : public webrtc::RTCStatsCollectorCallback {
public:
    explicit MediaStatsCallbackForTesting(std::function<void(std::string)> completion) :
        _completion(std::move(completion)) {
    }

    void OnStatsDelivered(const webrtc::scoped_refptr<const webrtc::RTCStatsReport> &report) override {
        if (_completion) {
            _completion(report ? report->ToJson() : std::string("[]"));
            _completion = nullptr;
        }
    }

private:
    std::function<void(std::string)> _completion;
};

// Signaling (media) thread.
inline void collectPeerConnectionStatsForTesting(webrtc::PeerConnectionInterface *peerConnection, std::function<void(std::string)> completion) {
    if (!peerConnection) {
        completion("[]");
        return;
    }
    peerConnection->GetStats(webrtc::make_ref_counted<MediaStatsCallbackForTesting>(std::move(completion)).get());
}

} // namespace tgcalls

#endif
