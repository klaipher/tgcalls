#ifndef TGCALLS_AUDIO_DEVICE_HELPER_H
#define TGCALLS_AUDIO_DEVICE_HELPER_H

#include <string>

namespace webrtc {
class AudioDeviceModule;
} // namespace webrtc

namespace tgcalls {

void SetAudioInputDeviceById(webrtc::AudioDeviceModule *adm, const std::string &id);
// restoreStereo: ask for two-channel playout again before it is initialised. The macOS device drops to one channel on a
// mono device and nothing else brings it back; a device that really is mono drops to one again. Spatial Voices only.
void SetAudioOutputDeviceById(webrtc::AudioDeviceModule *adm, const std::string &id, bool restoreStereo = false);

} // namespace tgcalls

#endif
