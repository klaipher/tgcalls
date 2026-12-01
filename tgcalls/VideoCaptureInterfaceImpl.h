#ifndef TGCALLS_VIDEO_CAPTURE_INTERFACE_IMPL_H
#define TGCALLS_VIDEO_CAPTURE_INTERFACE_IMPL_H

#include "VideoCaptureInterface.h"
#include <memory>
#include <functional>
#include "ThreadLocalObject.h"
#include "api/media_stream_interface.h"
#include "platform/PlatformInterface.h"

namespace tgcalls {

class VideoCapturerInterface;
class Threads;

class VideoCaptureInterfaceObject {
public:
	VideoCaptureInterfaceObject(std::string deviceId, bool isScreenCapture, std::shared_ptr<PlatformContext> platformContext, Threads &threads);
	~VideoCaptureInterfaceObject();

	void switchToDevice(std::string deviceId, bool isScreenCapture);
    void withNativeImplementation(std::function<void(void *)> completion);
	void setState(VideoState state);
    void setPreferredAspectRatio(float aspectRatio);
    void setThermalLevel(int level);
	void setOutput(std::shared_ptr<webrtc::VideoSinkInterface<webrtc::VideoFrame>> sink);
	void setStateUpdated(std::function<void(VideoState)> stateUpdated);
    void setRotationUpdated(std::function<void(int)> rotationUpdated);
    void setOnFatalError(std::function<void()> error);
    void setOnPause(std::function<void(bool)> pause);
    void setOnIsActiveUpdated(std::function<void(bool)> onIsActiveUpdated);
    webrtc::scoped_refptr<webrtc::VideoTrackSourceInterface> source();
    int getRotation();
    bool isScreenCapture();
    void reapplyOutputFormat();

private:
    void updateAspectRateAdaptation();

    webrtc::scoped_refptr<webrtc::VideoTrackSourceInterface> _videoSource;
#ifdef WEBRTC_ANDROID
	// Android: the JNI layer passes a temporary sink and the capturer holds the only other
	// reference; switchToDevice drops it before re-attaching, so a weak_ptr would expire.
	std::shared_ptr<webrtc::VideoSinkInterface<webrtc::VideoFrame>> _currentUncroppedSink;
#else
	std::weak_ptr<webrtc::VideoSinkInterface<webrtc::VideoFrame>> _currentUncroppedSink;
#endif
	std::shared_ptr<PlatformContext> _platformContext;
    std::pair<int, int> _videoCapturerResolution;
	std::unique_ptr<VideoCapturerInterface> _videoCapturer;
	std::function<void(VideoState)> _stateUpdated;
    std::function<void()> _onFatalError;
    std::function<void(bool)> _onPause;
    std::function<void(bool)> _onIsActiveUpdated;
    std::function<void(int)> _rotationUpdated;
	VideoState _state = VideoState::Active;
    float _preferredAspectRatio = 0.0f;
    int _thermalLevel = 0;
    void applyOutputFormat(int width, int height);
    bool _shouldBeAdaptedToReceiverAspectRate = true;
    bool _isScreenCapture = false;
};

class VideoCaptureInterfaceImpl : public VideoCaptureInterface {
public:
	VideoCaptureInterfaceImpl(std::string deviceId, bool isScreenCapture, std::shared_ptr<PlatformContext> platformContext, std::shared_ptr<Threads> threads);
	virtual ~VideoCaptureInterfaceImpl();

	void switchToDevice(std::string deviceId, bool isScreenCapture) override;
    void withNativeImplementation(std::function<void(void *)> completion) override;
	void setState(VideoState state) override;
    void setPreferredAspectRatio(float aspectRatio) override;
    void setThermalLevel(int level) override;
	void setOutput(std::shared_ptr<webrtc::VideoSinkInterface<webrtc::VideoFrame>> sink) override;
    void setOnFatalError(std::function<void()> error) override;
    void setOnPause(std::function<void(bool)> pause) override;
    void setOnIsActiveUpdated(std::function<void(bool)> onIsActiveUpdated) override;

	ThreadLocalObject<VideoCaptureInterfaceObject> *object();

    // Sets the thermal level (0..3) on every live capture interface and remembers it for the ones created later.
    // The level only limits the outgoing camera video while CallsRuntimeSwitches::thermalVideoLadder() is on.
    static void setThermalLevelForAll(int level);
    // Builds the output-format request again on every live capture interface (after the ladder switch changed).
    static void reapplyOutputFormatForAll();

private:
	ThreadLocalObject<VideoCaptureInterfaceObject> _impl;

};

// Adapts the app-facing VideoCaptureInterface (what the platform wrappers hand
// the group engines, both at construction and via setVideoCapture) to the
// engines' internal "get me the track source" contract. The returned getter
// must be called on the media thread, where the capture object lives. Shared
// by GroupInstanceCustomImpl and GroupInstanceReferenceImpl so that the two
// engines cannot drift apart on how a camera reaches the encoder.
std::function<webrtc::scoped_refptr<webrtc::VideoTrackSourceInterface>()> videoCaptureToGetVideoSource(std::shared_ptr<VideoCaptureInterface> videoCapture);

} // namespace tgcalls

#endif
