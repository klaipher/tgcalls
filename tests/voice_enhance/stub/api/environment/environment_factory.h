// Host-test stand-in for WebRTC M159's environment_factory.h. Never used in an app build.
#pragma once

namespace webrtc {

struct Environment {};

inline Environment CreateEnvironment() { return Environment(); }

}  // namespace webrtc
