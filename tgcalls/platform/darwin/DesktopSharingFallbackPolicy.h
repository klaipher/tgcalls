#ifndef TGCALLS_DESKTOP_SHARING_FALLBACK_POLICY_H
#define TGCALLS_DESKTOP_SHARING_FALLBACK_POLICY_H

// What macOS screen sharing does when ScreenCaptureKit is not available, free of ScreenCaptureKit so a host test covers
// it. There is no legacy capturer any more (CGDisplayStream and CGWindowListCreateImage are obsoleted in macOS 15):
// a capturer that cannot be created is a fatal error for the share, never a second capture path.

namespace tgcalls {
namespace sharingpolicy {

enum class Decision {
    UseScreenCaptureKit,
    ReportFatalError
};

// `disableKeySet` is the user default TGCallsDisableScreenCaptureKit and `legacyKeySet` is tgcalls.useLegacyScreenCapture.
// Both keys select the removed legacy capturer upstream; here they do nothing, so a machine that still carries one keeps
// sharing its screen.
inline Decision decide(bool capturerCreated, bool disableKeySet, bool legacyKeySet) {
    (void)disableKeySet;
    (void)legacyKeySet;
    return capturerCreated ? Decision::UseScreenCaptureKit : Decision::ReportFatalError;
}

} // namespace sharingpolicy
} // namespace tgcalls

#endif
