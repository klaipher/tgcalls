#ifndef TGCALLS_LOG_SINK_IMPL_H
#define TGCALLS_LOG_SINK_IMPL_H

#include "rtc_base/logging.h"
#include <fstream>
#include <sstream>
#include <string>

namespace tgcalls {

struct FilePath;

class LogSinkImpl final : public webrtc::LogSink {
public:
	// A call log that runs for hours must not fill the disk or the heap. The END of a call is what a bug report
	// needs, so a file log turns over at half of `maxBytes`: the full file is renamed to `<path>.1` and a new one
	// starts behind a marker line. Together the two files never exceed `maxBytes` and never lose the last lines
	// (collectors read `<path>.1` first, then `<path>`). The in-memory log keeps the newest half at `maxBytes`.
	static constexpr size_t kDefaultMaxBytes = 16 * 1024 * 1024;

	LogSinkImpl(const FilePath &logPath, size_t maxBytes = kDefaultMaxBytes);

	void OnLogMessage(const std::string &msg, webrtc::LoggingSeverity severity, const char *tag) override;
	void OnLogMessage(const std::string &message, webrtc::LoggingSeverity severity) override;
	void OnLogMessage(const std::string &message) override;

	std::string result() const {
		return _data.str();
	}

private:
	std::ofstream _file;
	std::ostringstream _data;
	bool _discards = false;
	size_t _maxBytes = kDefaultMaxBytes;
	size_t _writtenBytes = 0;
	std::string _path;

	void dropOldestHalf();

};

void configureDebugLogging(webrtc::LoggingSeverity debugBuildSeverity);

// The sink of a call comes and goes while the process keeps logging. WebRTC's replacement for these calls, LoggingConfig,
// is fixed once the first line is logged and cannot remove a sink, so the deprecated calls stay, here only.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
inline void addCallLogSink(webrtc::LogSink *sink, webrtc::LoggingSeverity severity) {
	webrtc::LogMessage::AddLogToStream(sink, severity);
}

inline void removeCallLogSink(webrtc::LogSink *sink) {
	webrtc::LogMessage::RemoveLogToStream(sink);
}

inline void setCallLogToStderr(bool logToStderr) {
	webrtc::LogMessage::SetLogToStderr(logToStderr);
}
#pragma clang diagnostic pop

} // namespace tgcalls

#endif
