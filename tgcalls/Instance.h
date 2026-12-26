#ifndef TGCALLS_INSTANCE_H
#define TGCALLS_INSTANCE_H

#include <cstdint>
#include <functional>
#include <vector>
#include <string>
#include <memory>
#include <map>

#include "Stats.h"
#include "DirectConnectionChannel.h"
#include "api/scoped_refptr.h"

namespace webrtc {
template <typename VideoFrameT>
class VideoSinkInterface;
} // namespace webrtc

namespace webrtc {
class VideoFrame;
class AudioDeviceModule;
class TaskQueueFactory;
} // namespace webrtc

namespace tgcalls {

class WrappedAudioDeviceModule;
class VideoCaptureInterface;

struct FilePath {
#ifndef _WIN32
	std::string data;
#else
	std::wstring data;
#endif
};

struct Proxy {
	std::string host;
	uint16_t port = 0;
	std::string login;
	std::string password;
};

struct RtcServer {
    uint8_t id = 0;
	std::string host;
	uint16_t port = 0;
	std::string login;
	std::string password;
	bool isTurn = false;
    bool isTcp = false;
};

enum class EndpointType {
	Inet,
	Lan,
	UdpRelay,
	TcpRelay
};

struct EndpointHost {
	std::string ipv4;
	std::string ipv6;
};

struct Endpoint {
	int64_t endpointId = 0;
	EndpointHost host;
	uint16_t port = 0;
	EndpointType type = EndpointType{};
	unsigned char peerTag[16] = { 0 };
};

enum class NetworkType {
	Unknown,
	Gprs,
	Edge,
	ThirdGeneration,
	Hspa,
	Lte,
	WiFi,
	Ethernet,
	OtherHighSpeed,
	OtherLowSpeed,
	OtherMobile,
	Dialup
};

enum class DataSaving {
	Never,
	Mobile,
	Always
};

struct PersistentState {
	std::vector<uint8_t> value;
};

struct Config {
	double initializationTimeout = 0.;
	double receiveTimeout = 0.;
	DataSaving dataSaving = DataSaving::Never;
	bool enableP2P = false;
    bool allowTCP = false;
    bool enableStunMarking = false;
	bool enableAEC = false;
	bool enableNS = false;
	bool enableAGC = false;
	bool enableCallUpgrade = false;
	bool enableVolumeControl = false;
	FilePath logPath;
    FilePath statsLogPath;
	int maxApiLayer = 0;
    bool enableHighBitrateVideo = false;
    std::vector<std::string> preferredVideoCodecs;
    std::string customParameters = "";
};

struct EncryptionKey {
	static constexpr int kSize = 256;

	std::shared_ptr<const std::array<uint8_t, kSize>> value;
	bool isOutgoing = false;

    EncryptionKey(
		std::shared_ptr<const std::array<uint8_t, kSize>> const value,
		bool isOutgoing)
	: value(value), isOutgoing(isOutgoing) {
    }
};

enum class State {
	WaitInit,
	WaitInitAck,
	Established,
	Failed,
	Reconnecting
};

// Defined in VideoCaptureInterface.h
enum class VideoState;

enum class AudioState {
	Muted,
	Active,
};

struct TrafficStats {
	uint64_t bytesSentWifi = 0;
	uint64_t bytesReceivedWifi = 0;
	uint64_t bytesSentMobile = 0;
	uint64_t bytesReceivedMobile = 0;
};

struct FinalState {
	PersistentState persistentState;
	std::string debugLog;
	TrafficStats trafficStats;
    CallStats callStats;
	bool isRatingSuggested = false;
};

struct MediaDevicesConfig {
	std::string audioInputId;
	std::string audioOutputId;
	float inputVolume = 1.f;
	float outputVolume = 1.f;
};

class Instance {
protected:
	Instance() = default;

public:
	virtual ~Instance() = default;

	virtual void setNetworkType(NetworkType networkType) = 0;
	virtual void setMuteMicrophone(bool muteMicrophone) = 0;
	virtual void setAudioOutputGainControlEnabled(bool enabled) = 0;
	virtual void setEchoCancellationStrength(int strength) = 0;

	virtual bool supportsVideo() = 0;
	virtual void setIncomingVideoOutput(std::weak_ptr<webrtc::VideoSinkInterface<webrtc::VideoFrame>> sink) = 0;

	virtual void setAudioInputDevice(std::string id) = 0;
	virtual void setAudioOutputDevice(std::string id) = 0;
	virtual void setInputVolume(float level) = 0;
	virtual void setOutputVolume(float level) = 0;
	virtual void setAudioOutputDuckingEnabled(bool enabled) = 0;
    // 48 kHz mono s16, native byte order. In the one-to-one engines an empty block clears the pending samples.
    virtual void addExternalAudioSamples(std::vector<uint8_t> &&samples) {
    }

    virtual void setIsLowBatteryLevel(bool isLowBatteryLevel) = 0;
    // Whether the device's power state (Low Power Mode, battery, thermal state) lets this side send AV1. Only
    // InstanceV2ReferenceImpl sends AV1; every other engine ignores it.
    virtual void setVideoSendAv1AllowedByPower(bool allowed) {
    }
    // Debug controls for the camera sender, applied at once and without a renegotiation: the codec forced to
    // `codecName` among the negotiated ones ("AV1", "H265", "H264", "VP9", "VP8"; empty: the engine's own choice) and
    // the bitrate cap in kbps (0: the engine's own). Only InstanceV2ReferenceImpl implements them.
    virtual void setVideoSendCodecOverride(std::string const &codecName) {
    }
    virtual void setVideoSendMaxBitrateKbps(int kbps) {
    }
    // The latest "video stats" line (InstanceV2ReferenceImpl; empty elsewhere and before the first one), for a debug
    // readout. Any thread.
    virtual std::string getVideoStatsLine() {
        return std::string();
    }

	virtual std::string getLastError() = 0;
	virtual std::string getDebugInfo() = 0;
	virtual int64_t getPreferredRelayId() = 0;
	virtual TrafficStats getTrafficStats() = 0;
	virtual PersistentState getPersistentState() = 0;

	virtual void receiveSignalingData(const std::vector<uint8_t> &data) = 0;
	virtual void setVideoCapture(std::shared_ptr<VideoCaptureInterface> videoCapture) = 0;
	virtual void sendVideoDeviceUpdated() = 0;
    virtual void setRequestedVideoAspect(float aspect) = 0;

	virtual void stop(std::function<void(FinalState)> completion) = 0;

	// Testbench only (tools/cli quality report): the engine's media statistics as a JSON array of
	// objects in WebRTC's RTCStats shape ("type": "inbound-rtp"/"outbound-rtp", "kind", the
	// standard field names), delivered on an engine thread. The apps never call it; an engine
	// without an implementation reports an empty array.
	virtual void collectMediaStatsForTesting(std::function<void(std::string)> completion) {
		completion("[]");
	}

};

template <typename Implementation>
bool Register();

struct Descriptor {
    std::string version;
	Config config;
	PersistentState persistentState;
	std::vector<Endpoint> endpoints;
	std::unique_ptr<Proxy> proxy;
	std::vector<RtcServer> rtcServers;
	NetworkType initialNetworkType = NetworkType();
	EncryptionKey encryptionKey;
	MediaDevicesConfig mediaDevicesConfig;
	std::shared_ptr<VideoCaptureInterface> videoCapture;
	std::function<void(State)> stateUpdated;
	std::function<void(int)> signalBarsUpdated;
    // Single-level form (effective level), used by the iOS and macOS bridges.
    std::function<void(float)> audioLevelUpdated;
    // Two-level form (own level, effective level), used by the Android bridge.
    // Set either one or both; both are called when both are set.
    std::function<void(float, float)> audioLevelsUpdated;
    std::function<void(bool)> remoteBatteryLevelIsLowUpdated;
	std::function<void(AudioState, VideoState)> remoteMediaStateUpdated;
    std::function<void(float)> remotePrefferedAspectRatioUpdated;
	std::function<void(const std::vector<uint8_t> &)> signalingDataEmitted;
	std::function<webrtc::scoped_refptr<webrtc::AudioDeviceModule>(webrtc::TaskQueueFactory*)> createAudioDeviceModule;
    std::function<webrtc::scoped_refptr<WrappedAudioDeviceModule>(webrtc::TaskQueueFactory*)> createWrappedAudioDeviceModule;
    std::string initialInputDeviceId;
    std::string initialOutputDeviceId;
    std::shared_ptr<DirectConnectionChannel> directConnectionChannel;
    // libopus's neural weights, for Opus DRED (InstanceV2ReferenceImpl only; group/GroupOpusDred.h): none, or a blob
    // that is not well formed, means no DRED. NANOGRAM PATCH: unless libopus has them built in
    // (groupOpusDnnWeightsBuiltIn); then not needed, and ignored.
    std::shared_ptr<const std::vector<uint8_t>> opusDnnWeights;
};

// Merges the two audio-level callbacks of a Descriptor into the (own, effective)
// form the call engines use. Returns an empty function when neither is set, so
// callers can keep skipping the levels timer.
inline std::function<void(float, float)> MakeAudioLevelsCallback(
		std::function<void(float)> single,
		std::function<void(float, float)> pair) {
	if (!single) {
		return pair;
	}
	if (!pair) {
		return [single = std::move(single)](float, float effectiveLevel) {
			single(effectiveLevel);
		};
	}
	return [single = std::move(single), pair = std::move(pair)](float ownLevel, float effectiveLevel) {
		single(effectiveLevel);
		pair(ownLevel, effectiveLevel);
	};
}

class Meta {
public:
	virtual ~Meta() = default;

	virtual std::unique_ptr<Instance> construct(Descriptor &&descriptor) = 0;
	virtual int connectionMaxLayer() = 0;
	virtual std::vector<std::string> versions() = 0;

	static std::unique_ptr<Instance> Create(
		const std::string &version,
		Descriptor &&descriptor);
	static std::vector<std::string> Versions();
	static int MaxLayer();

private:
	template <typename Implementation>
	friend bool Register();

	template <typename Implementation>
	static bool RegisterOne();
	static void RegisterOne(std::shared_ptr<Meta> meta);

};

template <typename Implementation>
bool Meta::RegisterOne() {
	class MetaImpl final : public Meta {
	public:
		int connectionMaxLayer() override {
			return Implementation::GetConnectionMaxLayer();
		}
		std::vector<std::string> versions() override {
			return Implementation::GetVersions();
		}
		std::unique_ptr<Instance> construct(Descriptor &&descriptor) override {
			return std::make_unique<Implementation>(std::move(descriptor));
		}
	};
	RegisterOne(std::make_shared<MetaImpl>());
	return true;
}

void SetLoggingFunction(std::function<void(std::string const &)> loggingFunction);

} // namespace tgcalls

#endif
