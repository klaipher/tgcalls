# tgcalls (Nanogram fork) changelog

Branch `nanogram` (renamed from `nanogram-shared` on 2026-11-14), shared by Nanogram for iOS and Nanogram for macOS. Base: Telegram's iOS line `telegram-ios-dev` (2bc227de).

Newest first. Fork-only commits, grouped by day; entries for new work go on top under `## Unreleased`, then are
moved under their date when the app repositories pin them.

## Unreleased

- 2027-01-01 (`b1956b2`). Signaling reads codec parameters by reference and copies the trivial media state without a move. No change in behaviour.

- 2027-01-01 (`cbbf6ea6e`). Call setup checks RTP extension identifiers before accepting the negotiation.

- 2026-12-31 (5c9e7be35) The iOS Metal video view requests a draw for a new frame or changed layout. Rendering remains independently switchable.

- **The Mac package compiles without a warning in Xcode** (2026-12-31). Xcode also asks for `-Wshorten-64-to-32`: eight
  sizes and times that fit 32 bits are converted explicitly. `Package.swift` reads WebRTC's headers as system headers.
- **No deprecated calls left** (2026-12-30), so the apps need no deprecation exception for this tree.
  - Spans for `CopyOnWriteBuffer` and `ArrayView`, `CreateUninitializedWithSize`, `CreateFromRfc4572`,
    `SetFrameTransformer`, the sample buffer layer's renderer, the recorded-audio overload with a capture time.
  - The video codec factories override the three-argument `QueryCodecSupport`, the one WebRTC's engine asks. For the
    scalability modes our calls ask about, the answers are the same as WebRTC's default ones were.
  - Call log sinks keep `AddLogToStream`/`RemoveLogToStream`/`SetLogToStderr` in `LogSinkImpl.h` under a pragma:
    `LoggingConfig` cannot add or remove a sink after the first log line.
  - Host tests use `test::RunLoop` (`//third-party/webrtc:run_loop`) instead of `AutoThread`.
  - Mac: cameras are listed with a discovery session of the same device types as before, `kCMIOObjectPropertyElementMain`.
  - Branches for systems older than iOS 26 and macOS 26 are gone, and with them their pragmas; each pragma that stays says
    why. A native codec builder without the current build method gives no codec (ours all have it).
  - `tgcalls_audio_device_ios.mm`: the debug build's playout recorder takes a path that cannot be nil.
- **The sources compile with `-Wall -Wextra` and every warning as an error**, except unused parameters (2026-12-30).
  - Initialiser orders match declarations, counters have the type they are compared with, unused variables, a function and a
    field are gone, `PROTO_DTLS` is named in a switch. `Package.swift` sets the flags for the Mac.
  - Mac: the sample buffer view answers `setForceMirrored:`, which its protocol promises (no caller today).
  - Checked: syntax check for iOS, macOS (release and debug) and, of the Android sources, with the NDK. On a Mac with two
    cameras the old and the new camera list are equal. No call was made.
- **Shell tests compile with every warning as an error** (2026-12-30).
  - `tests/*/run.sh`: `-Wall -Wextra -Werror`, no switched-off warning except unused parameters where WebRTC interfaces are
    implemented; WebRTC's headers are system headers. The log sink and audio policy tests compile again with the current
    WebRTC. Checked: every test here was run and passes.
- **Bridge headers say which pointers can be nil and how long buffers are** (2026-12-30).
  - `ios/` and `macos/PublicHeaders/TgVoipWebrtc/{BroadcastMediaC,BroadcastAudioCoreC}.h`: `__sized_by`/`__counted_by` and
    noescape, so Swift gets overloads that take spans; the bytes of a part may be nil when empty. Mac `LibYuvBinding.h` is annotated.
  - `OngoingCallThreadLocalContext.mm`: strings go to `std::string` through `utf8()`, which gives "" for nil or for text with no
    UTF-8 form; incoming video statistics skip an endpoint id that is not UTF-8.
  - `VideoCapturerInterfaceImpl.mm`: no size is asked of a source without a camera format (screens, own frames).
  - The Objective-C sources build with `-Werror=nullability-completeness -Werror=nullable-to-nonnull-conversion` for iOS and macOS.
  - Checked: syntax check of every Objective-C source for both platforms; the Swift callers type-checked. No call was made.
- **Mac broadcast video: the picture size limit holds for the whole probe** (2026-12-30).
  - `macos/Sources/BroadcastMedia/BroadcastVideoDecoder.cpp`: the probe sets the limit again before each packet, so a decoder
    it opens a second time has it too, and takes no streams that appear during the probe.
- libc++ extensive checks in the signaling, reflector and app-side broadcast sources (`tgcalls/v2/Signaling*`, `ExternalSignalingConnection`, `Reflector*`, `RawTcpSocket`, `ContentNegotiation`, `InstanceV2CompatImpl`, `EncryptedConnection`, `Message`, `GroupJoinPayloadInternal`, `json11` outside WebAssembly, `macos/Sources/BroadcastMedia`), set in each file before its first include, so every platform's build gets them. Release builds of the rest keep what the app sets. Parsing a signaling JSON message: 0.5% more instructions; the reflector port: 8 more checks, no more code.
- **Host builds keep memory-bug warnings** (2026-12-30).
  - `tools/cli/BUILD`: the targets that said `-w` use the app repository's `MEMORY_WARNINGS`; their sources pass it.
  - `ios/Sources/SharedAudioDeviceMixerTest.cpp`: follows the span interface of the app's broadcast audio core.
- **Mac broadcast audio and media: pointer and length are spans** (2026-12-30).
  - `macos/Sources/Broadcast{Audio,Media}`: unchecked pointer or length use is a build error in these sources
    (`diagnostic error "-Wunsafe-buffer-usage"`); `BroadcastSpan.h` turns a C pair into a span. `ChannelSamples`,
    `Core::enqueueSegment` and `Levels::update` take spans.
  - The headers carry the same error themselves: the one in a source starts after its includes.
  - Checked: the core, levels and part-header host tests under ASan and UBSan; a mutation run of the part header, audio
    and video parsers. No broadcast was watched.

- **The software AV1 encoder runs at SVT-AV1 parallelism level 1 instead of 3** (2026-12-30, r1230).
  - `SvtAv1Encoder.cpp`: 8% fewer instructions and about 6 MB less memory at 720p, the frame is ready about 2 ms later
    (measured on an M4 with frames paced at 30 per second). Not measured on an iPhone.

- **Calls on 18.0.0 and 19.0.0: a signaling packet no longer costs a 2 MB buffer** (2026-12-30, r1230).
  - `coreGunzipData` made a vector of the whole size limit for every packet. In the module (19.0.0) the interpreter
    zero-fills it byte by byte: 119 M instructions, 10-16 ms of an M4 on the media thread for each ICE candidate, and
    the module kept 2 MB until the end of the call. The buffer now starts at 16 KB (or 8 times the packet) and grows to
    the same limit: 2 M instructions, 0.2 ms, 1.8 MB less. A damaged or oversized packet costs 14% more than before.
  - The module's operand stack is 256 KB instead of 512 KB (`WamrCoreBackend.cpp`); the deepest use measured is 87 KB.
  - Checked: the module built with the pinned wasi-sdk 35 and the iOS flags, run in WAMR 2.4.6 on the host: same
    commands as before for 50 events; old against new inflate on 40,000 random, damaged and truncated bodies under
    ASan and UBSan. No call was made.

- **Stricter reading of call and broadcast data** (2026-12-30, r1230).
  - The reflector's TCP framing, broadcast part headers, JSON numbers and compressed signaling go through checked spans and defined conversions; a broken stream closes instead of stalling. Mac broadcasts have the picture size limit iOS has.

- **Group spatial audio follows the listener's head** (2026-12-29, r1230).
  - `SpatialAudioControl::setListenerYaw` (degrees, positive to the left) is added to each voice's azimuth when a frame is panned (`spatial::turnedAzimuth`); the stored places do not change. Yaw 0 is sample-identical, width 0 ignores it. macOS bridge: `-setSpatialListenerYaw:`. No iOS bridge yet.
  - Checked: `tests/group_spatial` (`testHeadYaw`). Not tried with headphones.

- **Mac camera captures at the rate the engine sends** (2026-12-28, r1230).
  - `TGCameraFormatSelection.h` `kCaptureFps` was still 25 after a7f2632 raised `kOutgoingCameraFps` to 30, so the Mac sent 25. It is now derived from that constant.
  - Checked: `tests/video_support/run.sh`. No call was made.

- **Group spatial audio: selectable width** (2026-12-28, r1230).
  - `CallsRuntimeSwitches::spatialVoicesDegrees` (0-40, 0 = off) scales the azimuth of each voice in `GroupSpatialAudio.h` (`chosenWidth`); set from the Mac app with `+setSpatialVoicesDegrees:`.
  - Checked: `tests/group_spatial`, plain and with ThreadSanitizer.

- **Calls: two sender switches, both off** (2026-12-28, r1230).
  - `CallsRuntimeSwitches::redundancyOnDemand`: the 1:1 P2P Opus encoder computes DRED only while loss is reported (`dred_on_demand` of the webrtc config, `OPUS_SET_DRED_ON_DEMAND` of the opus fork).
  - `CallsRuntimeSwitches::directScreenShare`: a 420f screen picture goes to the encoder as captured (`ScreenFrameBuffers.h`), with the colour matrix tagged, instead of NV12 to I420 and back. Each picture travels in a new pixel buffer over the same IOSurface, which holds the captured one until its last owner, VideoToolbox included, lets go. Past 3 held, or without an IOSurface, the picture is copied into an own buffer of the same format. The video capturer reads the switch when it is made.
  - With the switch on the peer's picture changes contrast: the direct 420f picture is signalled as full range, while the I420 path sends the same values signalled as video range. The H.264 session (video range) is rebuilt once, at the first direct picture.
  - Set from the app with `+setRedundancyOnDemand:` and `+setDirectScreenShare:`. Pin together with the webrtc and opus forks.
  - Checked: `tests/capture_frame_policy/run.sh` (three new tests), `tests/screen_frame_buffers/run.sh` (wrapper lifetime and copy against CoreVideo and VideoToolbox on macOS), `clang++ -fsyntax-only` of the changed files against the iOS SDK. The capturer was not run.

- **H.265 call encoder: the expected frame rate follows the call** (2026-12-28, r1230).
  - `TGRTCVideoEncoderH265` never set `ExpectedFrameRate` on iOS or macOS: its fixed 25 was behind `_usesRealTimeEncoding`, which follows low-latency rate control, and that is always off here. Every session now gets `maxFramerate` from the codec settings and then the frame rate of every `setBitrate:framerate:`, as the H.264 encoder does; 25 is the default for settings without a rate, and a rate of 0 keeps the one in use. A frame rate change is applied even when the bitrate stays inside the dead band, so `AverageBitRate` and `DataRateLimits` are sent again with it (`shouldApplyRate`, `expectedFrameRate` in `TGRTCVideoRecovery.h`).
  - Checked: `tests/video_recovery_policy/run.sh` (two new tests), `clang++ -fsyntax-only` of both encoders against the iOS SDK. Not run in a call.

- **Group calls run one noise suppressor in both engines** (2026-12-28, r1230).
  - `GroupInstanceReferenceImpl` (the Mac's default) follows `GroupNoiseMode` at start and on every toggle. On macOS it switches WebRTC's suppressor on the processing module, because a PeerConnection cannot change `AudioOptions` on a live source.
  - `GroupInstanceCustomImpl` applies the toggle to a live channel in "RNNoise only" mode with `ApplyGlobalOptions`; a send channel only stores its options.
  - `TGCALLS_GROUP_RNNOISE` (default 1): at 0 the capture processor only measures the speaking level and needs no RNNoise. iOS sets 0.
  - Checked: `clang++ -fsyntax-only` as macOS and as iOS with the macro at 0. `ChannelManagerTest` has a new live update check, not yet run; no call was made.

- **Calls on 14.0.0 write the quality line and the route; muted time no longer reads as lost audio** (2026-12-28, r1228).
  - `InstanceV2CompatImpl` asks the PeerConnection for stats every 5 s and logs the same `Call stats` line as `InstanceV2Impl` (audio inbound and remote-inbound reports, the selected candidate pair's send estimate). At stop it repeats the last sample as `(final)`.
  - Its state records carry `local`/`remote` = `turn` or `p2p` from the selected candidate pair.
  - `concealed` in the line is now concealed minus silent concealment, `silent X%` is printed apart, and `peer muted` marks the other side's microphone being off (`CallStatsLine.h`).
  - Checked: `tests/call_stats_line/run.sh`, `clang++ -fsyntax-only` of the two engines against the iOS SDK. Not yet run on a device.

- **iOS: the system mutes the microphone, and reports speech while it is muted** (2026-12-27, r1227). `enableSystemMute` was a dead switch on the shared call device: the children answered "no hardware mute", so `kAUVoiceIOProperty_MuteOutput` was never written and the muted-speech listener, which needs it, never fired. Now:
  - Every transport in `SharedAudioDeviceMixer` carries its call's mute; the system mute is on only while ALL calls on the device are muted (`isMicrophoneMuted()`), so a conference that joins muted does not silence a 1:1 call that is still talking. The group engines set it through their child device, the 1:1 context through `setIsMuted:` (its engines only stop sending).
  - The voice processing unit starts unmuted (it started muted, which would have silenced every 1:1 call) and gets the mute whenever it changes, before every start and when it is made again; before, a change during an interruption was lost. `AudioDeviceModuleIOS` keeps a mute requested before `Init()`.
  - `SharedCallAudioDevice.mutedSpeechHandler` reports the start and end of speech while muted.
  - Checked: `SharedAudioDeviceMixerTest` (two new tests), `mic_mute_policy_scan`, `clang++ -fsyntax-only` of the four files against the iOS 27 SDK. Not yet run on a device.

- **Telegram's development 0ab4088f merged** (2026-12-26, r1226; 36 upstream commits). What it brings:
  - A crash when a call's transport state changes after the call has stopped (eee7f4c, `UpdateAggregateStates_n`).
  - Relay-only calls no longer look up the other side's host names (4f025c6, `NativeNetworkingImpl::addCandidates` and the candidate filter).
  - Muted audio no longer leaks while a channel is being set up (26bf14d); malformed numbers in join-response candidates are skipped (e833cc1); empty ssrc groups are refused (faf9ca1, f0bffbb).
  - Group calls: levels are reported only for audio that arrived (73af539), departed receivers are released (cf3f1af), capture below 48 kHz is denoised (ce5edca), the noise suppression switch is atomic (282c44f), playout of the reference engine starts after its voice engine (559ccce).
  - Livestream audio (macOS): a reset always finds a free command slot (a5f51ab), a volume change with nothing queued queues nothing (24a8222), more than 32 mapped speakers no longer silence a part (0c77ae0), and parts are decoded by libopus directly (87c53cd).
  - One-to-one calls: receive volume (34f7a99) and shared screen sound (a998217); screen sharing stops when its screen goes away (0ab4088); Android receives AV1 (ae05179).
  - Decisions in the nine conflicts: `BroadcastAudioCore.cpp` and `BroadcastSpscQueue.h` are upstream's; `GroupAudioCapturePostProcessor` stays ours with upstream's atomic flag; `GroupInstanceCustomImpl` wraps the audio device in upstream's `withAudioFrameObserver` only when a frame hook is set; in `GroupInstanceReferenceImpl` our macOS "devices, then playout" step runs after the PeerConnection exists, beside upstream's; `InstanceV2Impl` and `InstanceV2ReferenceImpl` keep our `onAudioLevelsUpdated` and digital AGC2 next to upstream's volume and `AudioInjectionPostProcessor`; `DesktopSharingCapturer.mm` is ours. `BroadcastListenerAudio.cpp` includes `<opus/opus_multistream.h>`, the layout of the Mac's libopus headers.
  - Checked: `clang++ -fsyntax-only` of the 16 changed files the Mac compiles, against its built headers; host tests in `tests/`.

- **iOS call tone hand-off without a data race** (2026-12-21, r1219). `AudioDeviceIOS::_tone` was a `shared_ptr` written on `thread_` by `setTone` and read and reset on the real-time playout thread without synchronisation (undefined behaviour), the playout thread could clear a tone set a moment earlier (`_hasTone = false` after an empty read, and `_tone.reset()` at the end of a tone), and the last reference, with the tone's samples, was freed on the audio thread. Now `_toneLock` (an `atomic_flag`) guards the slot: `setTone` holds it for the swap, the playout callback only tries it and skips the tone for one buffer when it is taken; a finished tone is retired only if it is still the current one and moves to `_retiredTone`, and a replaced tone waits in `_replacedTone`; both are released by a later `setTone` on `thread_`. Model stress test under ThreadSanitizer (one writer, one playout thread, 20,000 swaps): no race reported.

- **iOS call tones no longer crackle** (2026-12-21, r1219, owner report on build 202612210206: the ringback knocks and wheezes on the iPhone). `CallAudioTone::samples()` returned the tone by value, so the playout callback (`AudioDeviceIOS::OnGetPlayoutData`, real-time audio thread, every I/O buffer) allocated and copied the whole tone (~580 KB for the ringback) on each call; it now returns a const reference, and a `static_assert` in the callback keeps it that way. Upstream has the same copy.

- 2026-12-21, Darwin warnings at the macOS 26 floor: the thumbnailer's bitmap info casts `kCGImageAlphaPremultipliedFirst` to `CGBitmapInfo` before OR-ing the byte order, its `API_AVAILABLE` sits after `class` (where the compiler applies it), and `VideoSampleBufferViewMac` enqueues through `sampleBufferRenderer` instead of the deprecated layer method.

- 2026-12-20, platform floor 26 (Nanogram owner decision): every Package.swift here declares 26 (macOS, and iOS where listed), the
  apps' own minimum, so SwiftPM test builds compile like the app.

- 2026-12-20, AV1 dav1d start retries respect dropped video (r1219 review 3): a dav1d start retry that was already due
  could run in the background, before `incomingVideoDropped` was looked at. `Av1SoftwareStartBackoff::mayAttempt(now,
  incomingVideoDropped)` now refuses while the video is dropped (no decoder is created, no attempt is spent, the retry runs
  on the first frame after video is shown again; Picture in Picture does not count as dropped). Host test
  `tests/av1_software_decoder`.

- 2026-12-20, AV1 dav1d fallback fixes from the r1219 recheck (r1219): `TGRTCVideoDecoderAV1` no longer recreates dav1d on
  every frame after a failed `Configure`: starts are spaced out (0.5 s, then 1 s) and end after 3 failures, logged once, with
  the stream staying on VideoToolbox and answering errors (WebRTC rate-limits its own keyframe requests)
  (`Av1SoftwareStartBackoff`). dav1d output is always 420f now: limited-range streams are stretched 16-235 to 0-255 in the
  NV12 buffer, as VideoToolbox's 420f output looks to the call renderers that sample the planes raw
  (`Av1ExpandNV12LimitedToFull`). Host test `tests/av1_software_decoder`. Picture in Picture: the app reports
  `incomingVideoDropped` only while backgrounded without PiP, so failures count while PiP shows (VT sessions survive there).

- 2026-12-20, AV1 calls fall back to dav1d (r1219, 78fa256, 50cb101): `TGRTCVideoDecoderAV1` wraps the VideoToolbox AV1
  decoder and a dav1d decoder behind `Av1DecoderFallbackPolicy`. After repeated VideoToolbox failures (a lost session counts
  only after 3 in a row with no decoded frame in between, and not while the app reports incoming video dropped in the
  background) it switches to dav1d for the rest of the stream and asks for a keyframe; the switch survives `releaseDecoder`.
  dav1d frames are converted to NV12 `CVPixelBuffer`s from a pool (420f for full range, 420v otherwise), the same buffer type
  VideoToolbox gives, so the 1:1 call view shows them. Host test `tests/av1_decoder_fallback`. macOS still excludes this file.

- 2026-12-19, macOS screen sharing on ScreenCaptureKit only (r1219, 1bb43c8, d08746c): the picker tiles (0.5 fps) take one
  `SCScreenshotManager` image per tick at tile size x2 (BGRA, never above the content, a multiple of 4, one request in flight,
  one shared `SCShareableContent` cache refreshed once before a source counts as missing, a fatal error reported once). The
  24 fps preview runs one `SCStream` through `ScreenCaptureKitCapturer` and hops frames to the main queue
  (`ScreenCaptureKitThumbnailer.{h,mm}`). Completion handlers check a cancel flag, so nothing runs after teardown; the fatal
  and pause callbacks are guarded against a destroyed owner (d08746c), which also lengthens the content cache and drops two
  unused defaults reads. The display and window list comes from `CGGetActiveDisplayList` and webrtc's `GetWindowList` (not
  obsoleted; same ids as `SCDisplay.displayID` and `SCWindow.windowID`), through `WEBRTC_MAC` branches in
  `DesktopCaptureSourceHelper.cpp` and `DesktopCaptureSourceManager.cpp`. `DesktopSharingCapturer` lost its legacy
  `DesktopCaptureSourceHelper` renderer: a capturer that cannot be created is a fatal-error callback, and the defaults keys
  `TGCallsDisableScreenCaptureKit` and `tgcalls.useLegacyScreenCapture` are no-ops (policy headers
  `ThumbnailCapturePolicy.h`, `DesktopSharingFallbackPolicy.h`). Needed because the Mac WebRTC build no longer has a screen
  or window capturer (webrtc 1987226). Host tests `thumbnail_policy`, `desktop_sharing_fallback`, Python
  `tests/source_guards/test_no_legacy_capture.py`, thumbnail configuration in `tests/screen_capture` (not run). Not built when
  written. The SwiftPM platform floor is unchanged (`.macOS(.v26)` does not exist under tools 5.5; the app's xcconfig compiles
  it at 26).
- 2026-12-19, calls video view (r1219, d2effd8): in `VideoSampleBufferView.mm` the I420 and NV12 paths released their pooled
  `CVPixelBuffer` only on success, so a `CMVideoFormatDescriptionCreateForImageBuffer` error leaked one pool buffer per
  failed frame. Both paths now release the owned buffer and the format description on that error path (as the Mac view did).
  A failed pixel copy (`CopyVideoFrameToNV12PixelBuffer`, `CopyNV12VideoFrameToNV12PixelBuffer` returned false) drops the
  frame instead of enqueueing stale pool content; the same check is in `VideoSampleBufferViewMac.mm`. The borrowed
  `RTCCVPixelBuffer` path is unchanged. Rare error path, no steady-state change. Note for readers: the `maxBufferCount`
  argument of `createPixelBufferPool...` is passed as `kCVPixelBufferPoolMinimumBufferCountKey`, so it is a pool minimum, not a cap.
- 2026-12-16, Debug Settings cuts (owner decisions): `CallsRuntimeSwitches` loses `livestreamHardwareDecoding` (nothing read it since 13.5; removed with the unused `group/LivestreamDecodePolicy.h`, `group/StreamRenderPolicy.h` and their host tests), `nativeCapturePath` and `systemNoiseSuppression` (now unconditional). iOS camera frames always travel as NV12 pixel buffers (`VideoCameraCapturer.mm`; macOS keeps its I420 path under `TARGET_OS_IPHONE`), with the burst-drop fallback to I420 in `CaptureFramePolicy.h` unchanged. `chooseCaptureProcessing` lost its switch argument: on iOS with the system voice-processing unit expected and no earlier failure the software noise suppression and the high-pass filter are dropped; `SystemVoiceProcessingLatch`, `SystemVoiceProcessingFallback.h`, the "platform"/"no-system-voice-processing"/"failed-earlier" reasons and the software suppressor are unchanged. The iOS bridge setters (`setLivestreamHardwareDecoding`, `setNativeCapturePath`, `setSystemNoiseSuppression`) and the macOS `setLivestreamHardwareDecodingEnabled:` are gone. Host tests updated (`audio_call_policy`, `call_system_policy` with static_asserts that the switches are gone).
- 2026-12-15: CALL-03, an app activation no longer restarts the voice-processing unit (iOS `AudioDeviceIOS::HandleInterruptionEnd`): `RTCAudioSession` posts an interruption end on every application activation, with no interruption before it, and the end handler stopped, uninitialised and restarted the unit each time (80 to 284 ms playout glitch, on the network thread). It now restarts only when `is_interrupted_` was set by a real begin event; otherwise it calls `HandleSampleRateChange()` (reinitialises only when the session's sample rate or buffer size changed) and `UpdateAudioUnit`.
- 2026-12-15: CALL-07, `Call stats` log line in 1:1 calls (`InstanceV2Impl`, `CallStatsLine.h`, test `tests/call_stats_line`): every 5th one-second stats tick and once when the call stops, one `RTC_LOG` line with the send estimate, outgoing loss and round trip, incoming packets, loss, jitter, concealed samples (whole call and last interval) and concealment events, read from the channel stats WebRTC already keeps (nothing is cleared, no new timer).
- 2026-12-07: A8 and A5 audio policy in the reference engines that 13.4.0 made reachable
  (`GroupInstanceReferenceImpl`, `InstanceV2ReferenceImpl`, `InstanceV2CompatImpl`), same pattern as
  `GroupInstanceCustomImpl` and `InstanceV2Impl`. A8: the group reference engine's `SetMicrophoneMute` is behind
  `audiopolicy::shouldUseHardwareMicrophoneMute()` (false on macOS; the V2 engines mute through the track and have no
  hardware mute call). A5: `auto_gain_control = false` on the microphone source unless `audiopolicy::analogAgcEnabled()`
  (not on a screencast source, which already has it off), and `audiopolicy::applyDigitalMicGain` on the
  `BuiltinAudioProcessingBuilder` config before the factory is built (not for a screencast). New host test
  `tests/mic_mute_policy_scan` scans the five engine sources: every `SetMicrophoneMute(` call has the policy guard
  within 12 lines, and each engine includes `AudioCallPolicy.h` and `CallAudioWebRtc.h` and applies both A5 calls.
  Syntax-checked (clang -fsyntax-only, macOS, C++20) against the Mac WebRTC headers; iOS and Android are unaffected because the policy is a no-op there.
- 2026-12-07, owner rule "always take upstream": the screen-share picker is upstream 55fad0c0's.
  `DesktopCaptureSourceViewMac.mm` is byte-identical to upstream (webrtc's `DesktopCaptureSourceManager` lists displays
  and windows; tiles and the large preview come from its capturers). Removed: `ScreenCaptureKitSources.{h,mm}` (the
  H28 `SCShareableContent` listing with its 1 s cache, `SCScreenshotManager` tiles, the 24 fps `SCStream` preview) and
  the helpers only they used (`TGScreenCaptureListedWindows`, `TGScreenCaptureFillSize`,
  `TGScreenCapturePreviewUsesScreenshots`, `TGScreenCaptureScreenshotInterval`, the thumbnail and preview
  configurations, `TGScreenCaptureWindowCandidate`/`ListedSource`), with their tests. Ported onto upstream's picker:
  nothing, because every H28 picker fix was specific to the `SCShareableContent` path (the main thread never waiting for
  it, webrtc's window rules reapplied to it). Sharing is unchanged: the picker's ids are the same CGWindowID and
  CGDirectDisplayID that `ScreenCaptureKitCapturer` takes. Tiles come from the legacy capture path again. Our H28
  capturer fixes stay (capturer, not picker).
- 2026-12-07: dead capture helpers removed: `TGScreenCaptureOutputSize`, `TGScreenCaptureStreamConfiguration` and
  `TGScreenCaptureSampleBufferIsComplete` had no production caller (upstream's `ScreenCaptureKitCapturer` builds its
  configuration and checks the frame status inline), so their host tests gave false assurance about Q5. Only
  `TGScreenCaptureTagFrame` and its two tests remain.
- 2026-12-07: records brought in line with the 13.4.0 merge: `NANOGRAM-CHANGES.md` (base, 14.0.0 on the Mac,
  three-argument `wrapFactory`, group initializer, crash fixes merged); `Package.swift` code comments removed (the Mac
  Swift rule), upstream's three kept.
- Merge of Telegram for macOS 13.4.0's tgcalls pin 55fad0c0 (branch `loom/beta-sync-2026-11-27`) into `nanogram`, owner
  rule "always take upstream": conflicts resolved with upstream's code, our changes ported on top. Merge base acbf59f.
  - Taken: live captions (e149fd8, 582a3c1, 26a4b92, cbf5b21: `macos/Sources/CallAudioTap`, the bridge's incoming-audio
    handler), the macOS reference group engine (eefff61, 9f164b4, 58277c1, 5dcd453, ff1122f, cfddf43:
    `GroupInstanceReferenceImpl` and `InstanceV2CompatImpl` are built by the Mac `Package.swift` now, device handling
    and playout restart in the reference engine, `useReferenceImpl` on the group initializer), Telegram's
    ScreenCaptureKit (42e7ff4, fa1df96: `ScreenCaptureKitCapturer` with `frameReceived`, driven by
    `DesktopSharingCapturer`), the legacy broadcast removal (acf64be), and its smaller fixes (broadcast command queue
    reserve, video decoder context swap, sample-buffer view rotation and gravity).
  - Our H28 ScreenCaptureKit capturer is gone; `VideoCapturerInterfaceImpl` always goes through
    `DesktopSharingCapturer` again. H28 fixes ported onto upstream's capturer: the share excludes the app's own windows
    on a display capture (a share of the call window never mirrors itself); output is tagged sRGB with the BT.601
    matrix (upstream asked for the display's colour space, which labels a wide-gamut screen wrongly), and a frame
    without a matrix attachment gets the BT.601 tag (`TGScreenCaptureTagFrame`, Q5); a still screen is repeated at most
    10 times a second by `StillScreenRepeater` (upstream repeated at about 1.5 frame intervals); a pause or a restart
    forgets the last picture, so a resumed capture never repeats the picture from before the pause (eb170af's rule).
    The picker is upstream's again (see the 2026-12-07 entry above). The defaults key
    `tgcalls.useLegacyScreenCapture` still switches ScreenCaptureKit off, next to upstream's `TGCallsDisableScreenCaptureKit`.
  - Mac bridge API (breaks callers): `makeIncomingVideoViewWithEndpointId:requestClone:completion:`'s completion gains a
    third argument (BroadcastVideoFrame callback); new `OngoingCallIncomingAudio` and `setIncomingAudioHandler:` (1:1 and
    group); the group initializer takes `useReferenceImpl:`. The Mac's
    `TelegramVoip/Sources/macOS/GroupCallContext.swift` must move with the pin.
  - MtProto DTLS seam: `TGCALLS_WEBRTC_WITHOUT_TELEGRAM_SEAMS` and its fallback are removed (upstream builds the seam
    on macOS too); the Mac builds the same klaipher/webrtc fork as iOS, which has the seams.
  - `calls::audio::wrapFactory` takes upstream's third argument (the DRED weights) in `GroupInstanceCustomImpl`,
    `GroupInstanceReferenceImpl` and `InstanceV2ReferenceImpl`; this needs the 13.4.0 `CallsMediaIsolation` package.
  - Kept ours: M159 names, `VideoSinkImpl` mutex, darwin HEVC NALU checks, DRED, `BoundedHistory`/`CallLogRedaction`
    includes, Metal renderer YCbCr matrix and range handling (`VideoMetalViewMac`).
  - Package.swift: no change to the Android or iOS source lists (no file added or removed outside `macos/` and
    `tgcalls/platform/darwin`).

- Crash fixes from Telegram for macOS 13.4.0 (its tgcalls pin 55fad0c0, branch `loom/beta-sync-2026-11-27`; none of them
  is on the iOS 13.5 line we are based on, 9437d612, or on `development`). Cherry-picked with `-x` unless noted; each
  touched region now matches upstream's 55fad0c0.
  - Output-device switch: `SetAudioOutputDeviceById` (`AudioDeviceHelper.cpp`) also stops recording when it is on, and
    initialises and restarts it after playout (upstream dae910e; ours 91420b7).
  - HEVC encoder output: `H265CMSampleBufferToAnnexBBuffer` (`platform/darwin/h265_nalu_rewriter.cc`) fails the frame
    when a NALU length field is truncated or points past the end of the buffer, instead of reading out of bounds
    (425af3e; 392e328).
  - macOS: `VideoMetalViewMac`'s `configure` returns without a Metal layer or renderer when Metal is unavailable, instead
    of asserting (b328ce7; 5e93391).
  - Desktop screen share: `DesktopCaptureSourceHelper::OnCaptureResult` drops a frame whose fitted size rounds down to
    0 px, instead of aborting in `I420Buffer::Create` (55fad0c; 8b7e6b0). The upstream commit has no DRED change; our
    DRED (da525a7) is untouched.
  - 1:1 calls (InstanceV2Impl, 7/8/9/12/13): `VideoSinkImpl` guards its sink list with a mutex in `OnFrame`,
    `OnDiscardedFrame` and `addSink`; `addSink` on the media thread could reallocate the vector while the decode
    thread walked it. Ported from 4d3f50e with the M159 names (`webrtc::VideoSinkInterface`, `std::optional`; d934291).
    Deadlock check: `addSink` runs only on the media thread and never calls a sink under the lock (`_lastFrame` is never
    assigned); `OnFrame` calls the sinks under the lock, and none of them (Darwin renderer adapters, the iOS/macOS
    group sink adapters, the CLI sinks) calls `addSink` or waits on the media thread (`setIncomingVideoOutput` only
    posts to it), so there is no same-thread re-entry and no lock-order cycle.
  - Build only: `Instance.h`, `group/GroupInstanceImpl.h` and `FakeAudioDeviceModule.h` include `api/scoped_refptr.h`
    instead of forward-declaring `scoped_refptr`, so Xcode 26's clang accepts M159's nullability annotations on it
    (b676377; 25f596f).
  - Not taken: f0b3358 (group calls stop delivering RTCP after teardown) is already here as upstream ffbf1c8's
    `_rtcpSubscriptionAlive` (merged with the 13.5 sync), the form upstream's 55fad0c0 keeps too. The macOS feature
    commits on that branch (live captions, ScreenCaptureKit capture, legacy broadcast removal, the macOS reference
    group engine, Windows-only 690e815) wait for the Mac 13.4.0 sync.
- Opus DRED with the weights built into libopus: `group/GroupOpusDred.{h,cpp}` `groupOpusDnnWeightsBuiltIn()`;
  `groupOpusDnnWeightsUsable` = available && (built in || well-formed blob); the encoder factory decides DRED by usability
  and passes on only a well-formed blob (`WellFormedOrNull`); descriptions say `weights built in`. Test:
  `GroupOpusDredTest.cpp` (`TestWeightsBuiltInThisBuild` and built-in branches; the blob assertions stay on the
  not-built-in branch).
- macOS: Opus DRED. `Package.swift` defines `TGCALLS_ENABLE_OPUS_DRED` and adds `macos/shims` (forwards
  `third_party/opus/src/include/{opus,opus_defines,opus_multistream,opus_types}.h` to `<opus/...>`). The `macos/` bridge gains
  the group initializer with `dredFixedPacketLossPercent:dredReceiveEnabled:opusDnnWeights:` (upstream 55fad0c0's, without
  `useReferenceImpl`) and the 1:1 one with `customParameters:opusDnnWeights:`; the old selectors forward 0/false/nil.
- macOS: remote call media can be decoded in the Mac app's sandboxed helper (port of upstream 6301cf7, Telegram for macOS 13.3.0). `DarwinInterface::makeVideoDecoderFactory` wraps its factory with `calls::video::wrapFactory` when `calls::video::enabled()`, and the 1:1 and group engines (InstanceV2Impl, InstanceV2ReferenceImpl, InstanceV2CompatImpl, GroupInstanceCustomImpl, GroupInstanceReferenceImpl) wrap their audio decoder factory with `calls::audio::wrapFactory(factory, calls::audio::enabled())` and set `calls::audio::makeMixer()` only when audio isolation is on. Every hunk sits behind `#if defined(WEBRTC_MAC) && __has_include("CallsRemoteAudio.hpp")` / `("CallsRemoteVideo.hpp")`: only the Mac app's `packages/CallsMediaIsolation` provides those headers, so iOS (which defines `WEBRTC_MAC`, but has no such header) and Android compile exactly what they did. The Mac-only `Package.swift` depends on `../../packages/CallsMediaIsolation` (product `CallsRemoteVideoClient`), as upstream's. Adapted, not cherry-picked: `MediaManager.cpp` no longer exists (legacy engine removed in the 13.5 sync); GroupInstanceCustomImpl and the reference engines wrap our DRED-capable `CreateGroupAudioDecoderFactory(...)`; `wrapFactory` takes two arguments (the Mac's 13.3.0 client; upstream's M159 port passes the DRED weights as a third). The Mac app decides what is on: Nanogram turns video on and keeps audio in-process, because the helper's Opus decoder would not get our `WebRTC-Audio-OpusGeneratePlc` complexity (deep PLC) and our NetEq lacks upstream's pending-payload handling.
- macOS: `tgcalls/v2/MtProtoDtlsTransport.cpp` is built again in the Mac-only `Package.swift`. 13.5's `NativeNetworkingImpl` creates it for 13.0.0's `network_use_mtproto` media transport, and the Mac app failed to link without it; the old exclusion dated from the desktop tg_owt without the TGCALLS seams, and the Mac now builds the same klaipher/webrtc M159 fork as iOS. iOS and Android already compile the file.
- macOS on WebRTC M159: three compile fixes for the Mac app's 13.3 merge (on `nanogram`). These are Mac-only files and the Mac-only manifest, and nothing behaves differently. `VideoMetalViewMac.mm`, `VideoSampleBufferViewMac.mm` and `DesktopSharingCapturer.mm` read `VideoFrame::rtp_timestamp()` because M159 removed the `timestamp()` alias. The value is the same 90 kHz RTP timestamp, read the way iOS's `VideoMetalView.mm` and Telegram's `macos/development-m159` already read it. `Package.swift` excludes `tgcalls/v2_4_0_0`. Its 4.0.0 signaling serializers have no callers and still pass `RtpExtension::id` as an `int`, which M159's `RtpHeaderExtensionId` does not accept. Telegram's `macos/development-m159` excludes the directory too, iOS's Bazel list never had it, and Android's CMake dropped it with its M159 pins (Android df7cbbe6, as Telegram-Android 13.4). The shared source stays upstream's. `Package.swift` also adds `SharedHeaders/ffmpeg/include` to the header search paths, as Telegram's macOS release branches have it (`macos/release-283553`, `macos/release-283573`, `macos/development-m159`). The 13.5 sync's `macos/Sources/BroadcastMedia` includes `libavcodec`/`libavformat`/`libavutil`, and the Mac app's `scripts/configure_frameworks.sh` syncs those headers into that directory.
- `GroupReferenceFieldTrialsTest`: the DRED keys are checked against `groupOpusDredAvailable()`. Built without `TGCALLS_ENABLE_OPUS_DRED` (all three apps: libopus with OPUS_DRED=OFF) asking for DRED answers nothing, which the test now expects; with DRED compiled in it checks the keys as before. Test only.
- Two M159 compile fixes in our own code, found by a syntax-only pass of the Android source list over WebRTC M159 (NDK r30 clang, every tgcalls and WebRTC source the Android app compiles): `voice_enhance/voice_enhance.cc` builds its capture-only APM with `BuiltinAudioProcessingBuilder().Build(CreateEnvironment())` (M159 removed `AudioProcessingBuilder`); the host test's stub gains the two M159 headers (`tests/voice_enhance/run.sh`: all passed). InstanceV2Impl's media-stats mapping writes `targetBitrate` as `target_bitrate->bps()` (M159's `VoiceSenderInfo::target_bitrate` is a `DataRate`). Android compiles both; iOS and macOS compile InstanceV2Impl.
- Android on WebRTC M159 (Telegram-Android 13.4): merge of upstream tgcalls acbf59f0 (`android-m159`, 9437d612 plus four Android commits; Telegram-Android 13.4.0 pins it) into `sync-13.5`. `platform/android/AndroidInterface.cpp` builds on M159 (the simulcast encoder factory implements `Create(env, format)` and hands `SimulcastEncoderAdapter` the environment; Java factory objects are adopted with `ScopedJavaLocalRef::Adopt`), bcd41bf. GroupInstanceReferenceImpl: headers it needs without `TGCALLS_ENABLE_AV1`, per-participant volume (`setVolume` sets the remote track's volume for the SSRC and re-applies it when the receiver is wired), playout started right after the factory on Android (the host renders the broadcast over the call's playout through an ADM data observer), decoded remote audio handed to `descriptor.onAudioFrame` and one camera layer in conferences (0286d73, 505422f). `TGCALLS_PRIVATE_CALL_SCREEN_AS_VIDEO` (iOS and Android, `group/ScreencastSendParameters.h`): InstanceV2CompatImpl (14.0.0) and CallCoreHost (18/19) send a private call's screen capture on the camera's transceiver on Android too, as on iOS (5c4a940); Desktop keeps dropping it. Conflict: InstanceV2ReferenceImpl keeps ours (a screen capture is sent on every platform, iOS with upstream's encoding, elsewhere with our detailed content hint), which already covers Android. iOS and macOS: no change in what they compile except the GroupInstanceReferenceImpl fixes, which apply to every platform.
- No upper-case `Tests/` beside our `tests/` (13.5 sync follow-up). Upstream 9437d612 added a top-level `Tests/` (CameraFrameRotationTest.cpp plus older copies of ContentNegotiationTest.cpp and SignalingSctpOptionsTest.cpp); on case-insensitive APFS it is the same directory as our `tests/`, so a checkout mixes both and a glob or a label sees whichever spelling the file system returns. `Tests/CameraFrameRotationTest.cpp` moves to `tests/camera_frame_rotation/CameraFrameRotationTest.cpp` (with `run.sh`, a header-only policy test: it passes with `-Wall -Werror`); the two older copies are deleted, the maintained ones are `tgcalls/v2/ContentNegotiationTest.cpp` and `tgcalls/v2/SignalingSctpOptionsTest.cpp`, which telegram-ios's BUILD builds. `Package.swift` drops the `Tests` exclude. telegram-ios's `camera_frame_rotation_test` reads the new path.
- `tools/cli/BUILD`: the CLI and its broadcast libraries include abseil from the official module (`-Iexternal/abseil-cpp+`) instead of the removed `third-party/webrtc/absl` and `third-party/webrtc/dependencies` trees; tgcalls headers such as `v2/SignalingSctpConnection.h` use `#include <absl/...>`, which only that path resolves.
- Sync with Telegram 13.5: merge of upstream tgcalls 9437d612 (the pin of Telegram-iOS release-13.5; 13.2 pinned c1de0882; merge base with ours 8d6dd4c6) into ours at 6c3020af, branch `sync-13.5`. **Needs WebRTC M159** (upstream ffbf1c8): the tree no longer builds against our M123 webrtc fork; the app moves `third-party/webrtc/webrtc` to Telegram's M159 (f52456fd) with our patches re-applied, the same day on iOS, Mac and Android.
  - What upstream brought: WebRTC M159 (every `rtc::` and `cricket::` name is `webrtc::` now, `std::optional`, `audio_processing_builder`, `DeprecatedGlobalFieldTrials`); the legacy engine (2.7.7/5.0.0: InstanceImpl, Manager, MediaManager, NetworkManager) and `v2/DirectNetworkingImpl` removed (`v2/InstanceNetworking.cpp` instead); broadcast (livestream) playback left tgcalls (StreamingMediaContext, AudioStreamingPart*, VideoStreamingPart, StreamingAudioRenderer, AVIOContextImpl, DarwinFFMpeg, ExtractCVPixelBuffer; Telegram-iOS plays livestreams from `submodules/TgVoipWebrtc/BroadcastAudio` and `BroadcastMedia` in the app); AV1 (`tgcalls/av1/`, VideoToolbox AV1 decoder, group AV1 screen-share top layer, InstanceV2ReferenceImpl AV1 send pin, behind `TGCALLS_ENABLE_AV1`); Opus DRED in group calls and in InstanceV2ReferenceImpl (10/11) with runtime weights (`group/GroupOpusDred`); iOS screencast as 60 fps hardware H264 up to 2-3 Mbit/s and private calls sending screen captures on every version on iOS (`group/ScreencastSendParameters`); SCTP signaling fast path and send-before-connected (`network_sctp_fast_path`, `network_sctp_send_before_connected`, off unless the server sends true); InstanceV2ReferenceImpl's per-call field trials and 5 s video stats log (`v2/VideoStatsLog`); camera rotation seeded from the interface orientation; iOS optional reduced ducking of other audio; debug playout recording (`platform/darwin/iOS/CallPlayoutRecorder`); macOS broadcast sources on M159 and live-caption PCM taps (`onCaptureFrame`); the CLI's split-process mixed-version matrix and broadcast testbench.
  - Conflicts, kept from both sides: platform `makeVideoSource` is upstream's two-argument form again (our `bool screencapture`, from the Android merge, existed only so Android could find the Java source of a capturer; upstream's Android finds it from the proxy, `getJavaVideoSource`); Android `_source[2]` and `AndroidContext`'s broadcast task lists go with it. Group video sink and empty-`ssrcGroups` guard: upstream's (it adopted Android's behaviour for every platform). VideoCaptureInterfaceImpl keeps our thermal ladder (`applyOutputFormat`, base `kOutgoingCameraFps` = 30, upstream's `kMaxCaptureFramerate` dropped as unused). Logging: our `configureDebugLogging` / release-stderr rules stay in every engine. Our APM policy (digital AGC2) moves to `BuiltinAudioProcessingBuilder` + `CustomAudioProcessing` in InstanceV2Impl and GroupInstanceCustomImpl. Bounded bitrate history, call-log redaction, int64 log timestamps, start-bitrate raise, media-stats testbench hook, 20 ms Opus packets: unchanged. `SignalingSctpConnection.*`, `SignalingSctpOptionsTest.cpp`, `ContentNegotiationTest.cpp`, `CallCoreHost`'s network manager, the macOS `BroadcastAudio`/`BroadcastMedia` sources and `macos/Sources/OngoingCallThreadLocalContext.mm`: upstream's files (ours were earlier picks of the same commits). `Package.swift`: upstream's exclude list plus ours (`CLAUDE.md`, `Dockerfile`, `docs`, `ios`, `voice_enhance`).
  - Neural concealment on M159: InstanceV2Impl and InstanceV2CompatImpl set upstream's trial string plus `TGCALLS_OPUS_NEURAL_PLC_TRIAL` with `DeprecatedGlobalFieldTrials::Set`, after the custom parameters are parsed (`WebRTC-DataChannel-Dcsctp/Enabled/` is gone: dcsctp is M159's only SCTP). InstanceV2ReferenceImpl no longer reads the process-wide string (upstream's `CreateP2PFieldTrials`), so its trials are wrapped in `NeuralPlcFieldTrials` (in the .cpp), which answers `WebRTC-Audio-OpusGeneratePlc` with `Enabled,complexity:5` while `audio_neural_plc` is on and passes every other key, DRED's included, to the call's own trials. `AudioLossPolicy.h` gains `kOpusGeneratePlcTrialKey` / `kOpusGeneratePlcTrialValue` (test: `tests/audio_loss_policy` checks they spell the same trial). The decoder-complexity patch must be re-applied on the M159 webrtc fork, whose Opus decoder now takes DRED `dnn_weights`.
  - 1:1 screen share on 10/11 (InstanceV2ReferenceImpl): upstream sends a screen capture there on iOS only (`kIosPrivateCallScreencast`, its iOS layer parameters) and still drops it elsewhere; ours keeps sending it on every platform: iOS takes upstream's encoding, other platforms our detailed content hint and `MAINTAIN_RESOLUTION`; the cap is `videoSendMaxBitrateBps()` (2 Mbit/s for a screen, as `screenshare::kScreenMaxBitrateBps`). `ScreenSharePolicy.h`: 2.7.7/5.0.0 are `NotSupported` / "none" now (`BitrateFloorOnVideo` removed with the legacy engine); test updated.
  - MtProto DTLS seam: compiled out when `SWIFT_PACKAGE` (upstream) or `TGCALLS_WEBRTC_WITHOUT_TELEGRAM_SEAMS` (ours) is defined.
  - CLI: `--ingress-loss` / `--egress-loss` / `--ingress-bandwidth` are parsed once, by our impairment parser (rates as 0..1 or `N%`, `300k`/`1.5M`), and mirrored into upstream's `gGroupDred`; group mode applies them, with delay, jitter and egress bandwidth, through upstream's split-aware `sfuSetNetworkParams`; upstream's `--sharer-ingress-loss` stays. In-process p2p keeps upstream's `ToneRenderer` (`Audio heard` line) unless the quality testbench plays speech (`PlayoutRenderer`, `Audio heard` -1). `--split` refuses the impairment and quality flags. The binary's sources take `split_channel`, `split_group`, `cli_signals.h` beside ours; the fake video source comes from upstream's `group_participant` library.
  - Dropped with the code upstream removed (no longer reachable): our livestream player changes (hidden-stream decode suspend, deadline render loop on the old player, VideoToolbox livestream decode and its `PlatformInterface` hooks, bounded frames per tick, skipped-part flush, the null-codec guard from 4f251c4), legacy v1's arm64 H.264 encoder, and our broadcast connected-delay timer. `LivestreamDecodePolicy.h` and `StreamRenderPolicy.h` (with their host tests) stay but nothing calls them; the `setLivestreamHardwareDecoding` switch is a no-op until the app-side player takes it.
  - `ios/` (the iOS bridge): Telegram-iOS 13.2 -> 13.5's changes to `submodules/TgVoipWebrtc/Sources`, `PublicHeaders` and `tests` merged three-way into ours (our thermal level, runtime switches, plane lengths, background drop of incoming video kept): `MediaStreaming.{h,mm}` removed, `BroadcastAudioChildModule.h`, `SharedAudioDeviceMixer.{h,cpp}` (+ test), `PublicHeaders/TgVoipWebrtc/BroadcastAudioCoreC.h`, `BroadcastMediaC.h`, `tests/dcsctp_registrations_test.sh` added.
  - Host tests: see the commit message.

- 1:1 call audio on lossy networks (owner-approved 2026-12-01). InstanceV2Impl (8.0.0, 9.0.0, 12.0.0, 13.0.0) sends 20 ms Opus packets instead of upstream's 60 ms (`audioloss::kOutgoingOpusPacketMs`), and InstanceV2Impl, InstanceV2CompatImpl and InstanceV2ReferenceImpl add `WebRTC-Audio-OpusGeneratePlc/Enabled,complexity:5/` (`TGCALLS_OPUS_NEURAL_PLC_TRIAL`) to their field trials: NetEq asks the Opus decoder for lost audio and the decoder runs libopus's deep PLC (needs the WebRTC fork's decoder-complexity patch and nanogram-deps' deep-PLC libopus). InstanceV2Impl now parses the custom parameters before setting its field trials. `audio_neural_plc: false` turns the concealment off; `test_opus_packet_ms` (CLI only, `TGCALLS_ALLOW_TEST_KNOBS`) sets the packet length for comparisons; `run-quality-matrix.sh --custom-params` passes parameters to both sides. Testbench (PESQ wide-band, 15% loss, 8 runs): 8.0.0 1.78 -> 2.86 (20 ms) -> 3.33 (20 ms + deep PLC); 14.0.0 2.34 -> 2.97; 40 ms packets gave nothing over 60. Cost: ~+16 kbit/s headers each way and ~+9% host CPU for 20 ms; deep PLC within noise. Host test `tests/audio_loss_policy`.
- CLI media-quality testbench (tooling only; no app path changes). p2p/reflector calls can now be impaired on the MEDIA path, not just signaling: `--ingress-loss` / `--egress-loss` (rate 0..1 or `N%`), `--ingress-bandwidth` (upstream 35ec5ab's names and meaning, without DRED: ingress = an endpoint's uplink, egress = its downlink) plus `--egress-bandwidth`, `--media-burst N` (Gilbert burst loss, mean burst N packets), `--media-delay MS`, `--media-jitter MS` (no reordering), `--media-queue-ms` (tail-drop queue of the cap, 250 ms), `--impair-side caller|callee|both`, `--impair-seed`, `--impair-rtp-only`. How: each side runs on its own `tgcalls::Threads` (installed in `StaticThreads::getThreads()` just before that side's instance is constructed, which every v2 engine reads once) whose network thread uses an `ImpairedSocketServer`: a `PhysicalSocketServer` whose UDP sockets push every sent datagram (RTP/RTCP, STUN, DTLS, reflector packets) through a seeded model (`tools/cli/media_impairment.*`, pure) and send it now, later (delay, bandwidth queue) or never (`tools/cli/impaired_network.*`). Group mode maps the same flags onto the Go SFU's per-participant simulators (`GoSfu_SetNetworkParams`, random loss only). `--quality` (implied by any impairment flag) prints one greppable line per metric family at the end, `QUALITY <side> <family> key=value ...`: NetEq concealment (`audio-neteq`), jitter buffer (`audio-jitter`), RTP loss (`audio-rtp`), bitrates (`audio-bitrate`), the same from 3 s in to the end (`audio-steady`, `--quality-warmup`), video frames/fps/freezes/resolution/QP (`video`, `video-rtp`, `video-steady`), and what the model did (`impairment-out`). `--record-playout DIR` writes `<side>-sent.wav` (the microphone reference) and `<side>-played.wav` (the fake speaker's playout) per side; `--audio-source FILE.wav` (48 kHz 16-bit) replaces the 440 Hz sine; both paced on a 10 ms wall-clock grid (`tools/cli/cli_audio.*`). `tools/cli/score_playout.py` aligns a pair and prints PESQ wide-band (when `pesq` is installed) and SNR; `tools/cli/run-quality-matrix.sh` runs versions 8.0.0/13.0.0/14.0.0 x loss 0/5/15/30% x bandwidth unlimited/300 kbit/s and writes a CSV. Engine side, test-only and additive: `Instance::collectMediaStatsForTesting` (default: `[]`), implemented by InstanceV2Impl (voice/video channel `GetStats`, mapped to RTCStats field names) and the two PeerConnection engines (`PeerConnection::GetStats` as JSON, `tgcalls/v2/MediaStatsForTesting.h`); no app calls it. Host test `tests/media_impairment/run.sh` = Bazel `//submodules/TgVoipWebrtc/tgcalls/tools/cli:media_impairment_test` (`tools/cli/media_impairment_test.cpp`).
- 1:1 and group calls send camera video at up to 30 fps, not 25 (upstream 4458813): `systempolicy::kOutgoingCameraFps` = 30 (a7f2632; ours carries the cap in `CallSystemPolicy.h`, which also sets the Mac capture rate and the thermal ladder's base; the ladder's lower steps are unchanged). The CLI's fake camera now goes through the video adapter and paces frames on a schedule, so the cap shows in the testbench (2b3758a, test-only part of 4458813). Host test `tests/call_system_policy` (ladder levels without a cap expect `kOutgoingCameraFps`).
- InstanceV2Impl drops its outgoing video or screencast channel object when the capture goes away (upstream c6aa289, adab857), on every platform; our three `WEBRTC_ANDROID`-only resets from dev/android (merged in eb27067) are gone, so the block matches upstream development. Before, on iOS and macOS a stopped camera left a stale send channel until renegotiation.

- 1:1 calls, 14.0.0 (InstanceV2CompatImpl) now speaks 8.0.0's signaling wire, as Telegram's own clients do (upstream e245ec7, cherry-picked on top of 1bfc721). Telegram's server A/B serves 14.0.0 to one end of a call and 8.0.0 (InstanceV2Impl) to the other; each end picks its framing from its own version string, so our 14.0.0 ran 13.0.0's framing (gzip over SCTP) against 8.0.0's EncryptedConnection messages and nothing crossed: the 14.0.0 side logs `DcSctpTransport2->OnError(error=PARSE_FAILED)` for every peer packet and stays on "Connecting". Seen on 2026-11-30 from Nanogram iOS (caller, 14.0.0) to official Telegram iOS (callee); upstream's commit message records the same shape in all 200 not_inited calls of its 2026-11-06 sample. The version-to-framing map is `tgcalls/v2/CompatSignalingFraming.h` (V1 7.0.0; V2 8.0.0, 9.0.0, 14.0.0; V3 otherwise; `network_kcp_experiment` moves any version to V3), pinned by `tgcalls/v2/CompatSignalingFramingTest.cpp` (superproject target `compat_signaling_framing_test`). `tools/cli/run-parity-tests.sh` and the CLI's `compat:<version>` mode from that commit are not taken (we do not carry them).
- InstanceV2CompatImpl is upstream c1de088's file again (1bfc721): our 51dbd05 re-implemented upstream c839645 (nosctp, mute, 8.0.0 compatibility) before it was public. Kept on top, all ours only: int64 StateLogRecord timestamps (b499ac4), call-log redaction (97292b5), bounded bitrate history (abbdaed), the audio-levels callback (eb27067), configureDebugLogging (ad9aa93). This restores upstream's V1/V2 paths and the post-answer offer hold, which e245ec7 relies on.

- 1:1 calls (InstanceV2Impl, 7/8/9/12/13): outgoing video no longer starts at 180p-360p. When the camera or a screen share turns on (`setVideoCapture` adds the outgoing channel) and again when its send channel is created for a capture that is on, the transport start bitrate is raised to 600 kbps (camera) or 700 kbps (screen) through `Call::SetClientBitratePreferences` (start only; min and max untouched), and only when `Call::GetStats().send_bandwidth_bps` is below that floor. Before, `adjustBitratePreferences(resetStartBitrate)` ignored its argument: an audio-only phase let ALR probes capped at twice the audio allocation pull a 2 Mbps estimate down to about 90 kbps, the camera then started at 43 kbps and WebRTC's initial frame dropper cut 720p to 180p within 150 ms (tester log, Nov 5); even the default 300 kbps start dropped 720p to 360p. `adjustBitratePreferences` still sets no start (it runs on every renegotiation, where a start value would restart estimation from it). Policy in `tgcalls/VideoStartBitratePolicy.h`, host test `tests/video_start_bitrate_policy/run.sh` (823e73b). Log line: `Call: outgoing video starts, start bitrate raised from <estimate> to 600000 bps`.
- Call logs no longer carry both sides' IP addresses, the ICE password or DTLS fingerprints. New header-only `tgcalls/CallLogRedaction.h` (`redactForCallLog`): IPv4/IPv6 addresses are shortened as WebRTC's `ToSensitiveString` prints them (`203.0.113.x`, `2001:db8:85a3:x:x:x:x:x`), JSON `"pwd"` / `"fingerprint"` values and SDP `a=ice-pwd:` / `a=fingerprint:<alg>` values become `[redacted]`; candidate type, protocol, port, network id, ufrag and the hash algorithm and DTLS role stay readable. Applied to `sendSignalingMessage:` / `processSignalingData:` in InstanceV2Impl, InstanceV2CompatImpl and InstanceV2ReferenceImpl and to the wasm core's `[core]` lines (CallCoreHost); ReflectorPort's ping and "is now ready" lines use `ToSensitiveString` like its other lines. JSON shape unchanged (testbench greps still match). Host test `tests/call_log_redaction/run.sh` (97292b5). Before: every call log a tester shared held the full signaling JSON (public, LAN and IPv6 addresses of both callers, ICE credentials, fingerprints) and 100-300 reflector address lines; the "Remove Sensitive Data" toggle never reached tgcalls.
- `voice_enhance/`: the headset / far-microphone voice chain (S0 classify, high-pass, noise suppression with WebRTC APM or RNNoise, EQ, narrowband-to-wideband extension, AGC2 and limiter, late-reverb suppression, CPU-time fallbacks) moved here from Nanogram Android's `jni/voice_enhance.cc`, DSP unchanged (301abb1; the JNI functions stay in Android's `jni/voice_enhance_jni.cc`). C API in `voice_enhance.h` (`ve_create/process/flush/delay_samples/...`), no platform types. Android compiles it from this checkout; iOS and macOS do not use it yet (`Package.swift` excludes the directory). Host test `tests/voice_enhance/run.sh` (APM stand-in, real RNNoise): every route, both noise paths, bad input, level control.
- Livestream audio decode: `AudioStreamingPartPersistentDecoder` checks the codec context before `avcodec_send_packet`; a stream whose codec fails to open used to reach it with a null context (crash). 4f251c4; same fix as Mercurygram ea4c440b6 (GPL-2.0), reimplemented, not copied.
- Host test scripts under `tests/` default `TG_OWT` to `../../../webrtc` (the Mac app's submodules/webrtc, no `src/` level); docs now point at `ios/`, `tools/` and the webrtc fork instead of the removed tg_owt and old `submodules/TgVoipWebrtc` paths. `CLAUDE.md` lists `ios/` and `macos/`; `NANOGRAM-CHANGES.md` says `Package.swift` keeps `ios/` out of the target.
- `Package.swift` (macOS SwiftPM target, root path `.`) excludes `ios/`: the iOS bridge added in the next entry down would otherwise be compiled into the Mac target (UIKit sources, duplicate `OngoingCallThreadLocalContext`). Mac-only manifest; no source change.
- Merge of Android's `nanogram-android` (545f5ae) into this branch: one call engine for iOS, macOS and Android. `makeVideoSource` takes `bool screencapture` on every platform; `Descriptor` has both `audioLevelUpdated(float)` and `audioLevelsUpdated(float, float)` (`MakeAudioLevelsCallback`); `OnRenegotiationNeeded` goes through `requestRenegotiation()` (Android 03d7b86, ea0f24e); the Android platform layer is carried unchanged. Details and per-file resolutions: docs/NANOGRAM-MERGE.md
- Android's behaviour changes in shared files are guarded with `WEBRTC_ANDROID` so iOS/macOS are unchanged: no last-frame replay in `VideoSinkImpl`, empty `ssrcGroups` ignored, `InstanceV2Impl` resets outgoing video/screencast channels on capture change or video off, `_currentUncroppedSink` is a `shared_ptr` (a `weak_ptr` expired on camera flip)
- `tools/build_wasm_core.sh` (reference core wasm with the iOS genrule flags, then embedded source) and `tools/check_android_cmake.sh` (tgcalls sources missing from Android's CMake; today only the three host tests)
- `ios/`: the iOS Objective-C++ bridge (module TgVoipWebrtc: `Sources/`, `PublicHeaders/TgVoipWebrtc/`, `tests/TestNegotiation.mm`) moved from the iOS repository, byte-identical (cmp), not merged with `macos/` (merging into `apple/` waits for the owner)
- `tools/wasm_to_source.py` (embeds the wasm reference core as a C++ array), from the iOS repository

- Telegram for macOS 13.2's broadcast playback through the Mac call audio device (Telegram's `38dcea1`, the tgcalls commit telegram-macos ec221d85 pins): `macos/Sources/BroadcastMedia/*` (the livestream part reader and video decoder the Mac's `GroupCallBroadcast*` player uses) and `OngoingCallThreadLocalContext.mm`'s `broadcastAudioCore`; in shared code `GroupInstanceDescriptor.onPlayoutFrame`, an optional playout callback, empty by default, so iOS is unchanged. Cherry-picked with `-x`.

Sync with Telegram 13.2 (tgcalls c1de0882 on development, not public). Source of each change: the public `dev/android` cherry-picks of Telegram's own commits where they exist (`git cherry-pick -x`), a re-implementation where not.

- Every SCTP-signaling engine (11.0.0, 14.0.0, 18/19, as 12/13 before) reads `network_sctp_t1_init_ms` / `_t1_cookie_ms` / `_max_backoff_ms` through `SignalingSctpConnection::Options::fromCustomParameters`; each connection logs its values (af52b5d, picked from dev/android 12ab3b3 = development 8d5e7e0)
- The SCTP timer values are range-checked (1-60000 ms, numbers beyond int read as absent), `SignalingSctpConnection` takes `Options` with no default, host test `SignalingSctpOptionsTest.cpp` (1d574df, dev/android d96660e = development c5ef736)
- `network_reflector_resolve_remote_candidate_ip` defaults to on in every engine that reads it (`getCustomParameterBoolDefaultTrue`); only an explicit `false` turns it off (59a614e, dev/android 545f5ae = development c1de0882)
- ContentNegotiation: `removeOutgoingChannel` walks `_outgoingChannelDescriptions`; a camera turned off before the peer answered no longer returns as a second video channel; host test `ContentNegotiationTest.cpp` from the public look-alike tmacos 10dc9ae (1e99bc9; Telegram's 44e528e)
- InstanceV2CompatImpl (14.0.0): `network_signaling_nosctp` selects `ExternalSignalingConnection`; mute sets the audio sender's `encodings[0].active` and re-applies it after every negotiation step (51dbd05; Telegram's c839645, re-implemented)
- Not taken then (taken by the Android merge, see Unreleased): 11.0.0 `OnRenegotiationNeeded` routed through `requestRenegotiation` (03cd2c5); CompatImpl 7.0.0/8.0.0/9.0.0 framing (unreachable: the app registers InstanceV2Impl first for those versions); `Package.swift` "native SwiftPM WebRTC" (d69ed2f; different Mac integration)

- 1:1 screen share (3862bdc, corrected in the fix-pass commit): calls negotiate 9.0.0 (the app reverses the version list), so the visible change is InstanceV2Impl's separate screencast channel for Mac screen shares; the 10/11 PeerConnection path is a rare fallback. The Mac marks `desktop_capturer_` sources as screen captures; `ScreenSharePolicy.h` maps the negotiated version to how the screen is sent (7/8/9/12/13 screencast channel, 10/11 video channel with screen-content settings, 2.7.7/5.0.0 bitrate floor); InstanceV2ReferenceImpl no longer drops a screen capture; every call logs its version and screen mode (expected on a normal call: `negotiated version 9.0.0, screen share mode separate-screencast-channel`). Thermal video ladder (when on): a screen share keeps its size and drops frame rate only (15 fps from level 2, 10 at level 3); before, `isScreenCapture` switched the ladder off entirely, now that the Mac sets the flag it would have disabled protection for Mac screen shares

## 2026-11-04

- Livestream: a suspended (hidden-window) stream no longer holds the render tick at the 8 ms video floor (54220d6)
- Legacy v1 calls keep the upstream codec offer: H.264 only on x86_64 (pending the owner) (270a17d)
- Calls: thread priorities, the videoChat audio session mode and the macOS audio workgroup are removed (owner decision) (aa1549b)
- Bazel policy tests read the single-sourced test mains; tests added for the H.264 rule (3b15762)
- Call log: at the size cap keep the newest half behind a marker instead of dropping the rest of the call (05b5cf8)
- Legacy v1 calls on arm64 use the hardware H.264 encoder: supportsEncoding(H264) is no longer inverted (47d12fc)
- Host tests follow the merged policies: Mac video_support drops the deleted decode helpers (covered by livestream_decode_policy), concurrent session cap and switch defaults added (db02c26)
- Group audio: the audio-input flag is iOS-only in the Mac build (7452db5)
- Merge nanogram-mac-integration into the iOS tgcalls fork: one implementation per concept (ee0216b)
- Livestream: the skipped-part decoder flush waits for the next part instead of hitting a part resumed in its middle (3e7eaab)
- Livestream: resuming a hidden stream flushes the decoder after skipped parts and decodes at most 6 frames per tick (54d5896)
- H.264 low-latency (Q6): runtime failure latch, standard session after a failure, encoderLowLatency kill switch (7b8c62b)
- Group calls: Bluetooth (8/16 kHz) capture resamples every frame while the round trip is on; groupNarrowbandProcessing switch (f40c7fc)
- Screen share: a still screen keeps reaching the encoder (the last frame is sent again every 100 ms) (5541910)
- Review fixes: camera capture capped at the engine's 25 fps without a fixed frame duration, 32 kHz voice processing only at 12 kbps or less, Opus complexity leaves low-rate complexity alone (26a893e)
- Batch C: quieter call timers, deadline-based livestream render loop, hidden-livestream decode suspend, local outgoing camera cap and thread QoS options (642c43f)
- Batch B audio: group noise mode, digital AGC2, Opus complexity and APM rate switches, no hardware mic mute on macOS (27d6476)
- V3: libavutil/pixdesc.h needs C linkage in VideoStreamingPart.cpp (34da1d0)
- V4: Mac camera picks a stable 720p 30 fps format, locks capture to 30 fps and starts off the main thread (calls.cameraFormatV2) (e5eb430)
- V3: livestream video can decode with VideoToolbox behind tgcalls.livestreamHardwareDecode, with a sticky software fallback (e004829)
- Host tests for batch A video helpers, including a real VTPixelTransferSession crop (16f13be)
- Batch A video: VideoToolbox decoders and the H.265 encoder recover from stale sessions on the Mac, H.265 starts at its real bitrate, frame planes have their real length (8594360)

## 2026-11-03

- R2-29: group calls skip RNNoise with noise suppression off; non-48 kHz capture keeps its processed audio (a598e27)
- R2-30: release builds send nothing to WebRTC's debug log, so INFO lines are not formatted without a sink (013adcb)
- H28 follow-up: the main thread never waits for SCShareableContent (93693e5)
- Merge nanogram-mac-runtime into nanogram-mac-integration (c0ac4d9)
- H28: the screen-share picker lists sources from SCShareableContent and draws its tiles with SCScreenshotManager (df6280d)
- Q5: screen shares stay limited-range BT.601 and say so end to end (e9a1405)
- Q14: the Mac Metal renderer converts YCbCr with the frame's matrix and range, and renders NV12 frames without a CPU toI420 copy (6f098d2)
- macOS: build against desktop-app tg_owt, which has no TGCALLS SEAM patches (6e0caba)
- Q6: Mac call video encoders use VideoToolbox low-latency rate control and real-time mode, with a fallback (9ab1773)
- H28: screen sharing captures with ScreenCaptureKit, scaled and converted on the GPU (e7b02f1)
- M18: keep the host log-sink test out of the TgVoipWebrtc target (9cb2fb2)
- macOS package: keep tools, docs and the wasm core out of the SwiftPM target (bbe5473)
- M18: no in-memory WebRTC log without a log path; stderr and INFO only in DEBUG (469020f)

