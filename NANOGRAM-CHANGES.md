# How this tgcalls differs from Telegram's

Upstream: https://github.com/TelegramMessenger/tgcalls. Base: upstream 9437d612 (Telegram-iOS 13.5) and 55fad0c0 (Telegram for macOS 13.4.0, merged b1a11534; 13.5 merged on branch `sync-13.5`; see "Sync with Telegram 13.5" below; development 0ab4088f merged on 2026-12-26). Needs WebRTC M159. Ours: branch `nanogram` (renamed from `nanogram-shared` on 2026-11-14). One
implementation for iOS and macOS: the former `nanogram-mac` branch is merged into it (ee0216b). History of changes:
[CHANGELOG.md](CHANGELOG.md). Format: docs/fork-records.md in klaipher/nanogram.

First version, assembled from commit subjects and the iOS repository's `docs/subsystems/tgcalls/`. Entries marked
(check) were not re-verified against the code.

### Call extension identifiers

- The v2 signaling reader accepts integral IDs supported by WebRTC. This keeps call setup consistent on all three clients (`cbbf6ea6e`).
- Suitable for upstream. Keep the checked WebRTC factory on sync and run the RTP source guard and the compile-time boundary checks in `Signaling.cpp`.

### iOS call video drawing
- What: The iOS Metal video view requests a draw for a new frame or changed layout. Rendering remains independently switchable.
- Why: Avoid display callbacks while the picture is unchanged. Draw the first frame even with a zero timestamp.
- Where: `tgcalls/platform/darwin/VideoMetalView.mm` (`5c9e7be35`).
- Upstream: yes, the change is local to Apple platforms.
- Sync: Exercise the clone view, the frame held during rotation, off-window restoration and the enabled property. Run test_shared_energy.py in the iOS repository.

### Bridge: nullability and buffer sizes in the headers (2026-12-30)
- What: the public headers state nullability for every pointer and the length of every byte buffer; the Objective-C sources have no implicit nullable to nonnull conversion.
- Where: `ios/` and `macos/PublicHeaders/TgVoipWebrtc`, `OngoingCallThreadLocalContext.mm` (`utf8()`), `tgcalls/platform/darwin/{RTCH265ProfileLevelId,VideoCapturerInterfaceImpl}.mm`.
- Why: Swift sees real optionals and span overloads.
- Upstream: yes, as is.
- Sync: pass new `NSString` values to `std::string` through `utf8()`.

### libc++ extensive checks for signaling, reflector and broadcast sources (2026-12-30)
- What: these files define `_LIBCPP_HARDENING_MODE_EXTENSIVE` before their first include.
- Where: `tgcalls/v2/Signaling*.cpp`, `tgcalls/v2/ExternalSignalingConnection.cpp`, `tgcalls/v2/Reflector*.cpp`, `tgcalls/v2/{RawTcpSocket,ContentNegotiation,InstanceV2CompatImpl}.cpp`, `tgcalls/{EncryptedConnection,Message}.cpp`, `tgcalls/group/GroupJoinPayloadInternal.cpp`, `tgcalls/third-party/json11.cpp` (not in the WebAssembly call core), `macos/Sources/BroadcastMedia/*.cpp`.
- Why: they read what another side sends; defensive checks are worth their small cost outside the media hot paths.
- Upstream: no.
- Sync: keep the three lines at the top of each file; add them to a new signaling or reflector source.

### Mac broadcast audio and media: checked pointer and length use (2026-12-30)
- What: the broadcast sources of the Mac take spans, and unchecked pointer or length use does not build in them.
- Where: `macos/Sources/BroadcastAudio`, `macos/Sources/BroadcastMedia` (`BroadcastSpan.h`).
- Why: they read data from other people; the same rule as the app's iOS copy.
- Upstream: no.
- Sync: keep the `#pragma clang diagnostic error` below the includes of each source.

### Voice enhancement core (shared)
- What: the platform-neutral DSP of the "Voice enhancement" recording feature: C API `ve_create / ve_process / ve_flush / ve_delay_samples / ve_get_class / ve_get_level / ve_set_level / ve_take_average_block_micros / ve_destroy`, 48 kHz mono int16, profiles HEADSET, PHONE_FAR, ANALYZE. Uses WebRTC `AudioProcessing` (noise suppression, AGC2) and RNNoise.
- Where: `voice_enhance/` (header comment says what each platform calls), host test `tests/voice_enhance/`. Android's JNI glue stays in the Android repository.
- Why: one shared source for iOS, macOS and Android (owner rule); it was Android-only.
- Upstream: no.
- Sync: `Package.swift` excludes the directory until the Mac app wires it; the app's build needs WebRTC and RNNoise headers on the include path.

### Call core module: small inflate buffer and operand stack (2026-12-30)
- What: `coreGunzipData` starts with 16 KB (or 8 times the packet) and grows to the size limit; the WAMR operand stack is 256 KB.
- Where: `tgcalls/v2wasm/CoreGzip.cpp`, `tgcalls/v2wasm/WamrCoreBackend.cpp`.
- Why: a 2 MB vector per packet took 119 M instructions inside the interpreter and stayed in the module's memory.
- Upstream: yes, as is.
- Sync: the module is built from these sources; there is no embedded copy to refresh.

### Spatial voices in group calls (2026-12-28)
- What: each remote voice of a group call is panned to its person's place in the grid; width 0 to 40 degrees
  (`CallsRuntimeSwitches::spatialVoicesDegrees`, 0 = off), optionally turned against the listener's head
  (`SpatialAudioControl::setListenerYaw`).
- Where: `tgcalls/group/GroupSpatialAudio.h`, the mixer hook in the group instances, `macos/` bridge, `tests/group_spatial/`.
- Why: owner request; the Mac app only so far.
- Upstream: no. Sync: the mixer must keep asking the source for frames through the wrapper.

### macOS platform layer
- What: ScreenCaptureKit screen sharing (upstream 13.4.0's `ScreenCaptureKitCapturer` behind `DesktopSharingCapturer`, with our H28 fixes on top: own app excluded from display shares, sRGB and BT.601 tagging, still-screen repeat at most 10 per second, no stale picture after a pause), VideoToolbox decoders and
  H.265 encoder recovery (the livestream VideoToolbox decode went with upstream's old livestream player in the 13.5 sync), low-latency VideoToolbox rate control for call video, Metal renderer converts YCbCr with the
  frame's matrix and range (NV12 without a CPU copy), stable 720p30 camera format started off the main thread.
- Where: `tgcalls/platform/darwin/`, `macos/`, `Package.swift` (SwiftPM package for the Mac app).
- Why: the Mac app has no platform layer upstream; battery and latency on Apple Silicon.
- Upstream: no (Apple-only code), though the policies below are generic.
- Sync: host tests in `tests/` and the Bazel policy tests (`TgVoipWebrtc/BUILD` in klaipher/nanogram); `Package.swift` must keep `ios/`, tools, docs and the wasm core out of the target.

### iOS bridge
- What: the Objective-C++ bridge for iOS (`OngoingCallThreadLocalContext`, `MediaStreaming`, `MediaUtils.h`, public headers, `TestNegotiation.mm`).
- Where: `ios/` (module name stays TgVoipWebrtc). Separate from `macos/`; merging into `apple/` needs the owner's go.
- Upstream: no.
- Sync: iOS BUILD points at `tgcalls/ios/`; content was moved byte-identical.

### AV1 decoder fallback (iOS)
- What: `TGRTCVideoDecoderAV1` falls back from VideoToolbox AV1 to dav1d for the rest of a call after repeated hardware failures (`av1/Av1DecoderFallbackPolicy.h`), with dav1d output as NV12 pixel buffers.
- Where: `platform/darwin/TGRTCVideoDecoderAV1.mm`, `av1/Av1DecoderFallbackPolicy.h`, `tests/av1_decoder_fallback/`. The Mac excludes this file (Package.swift).
- Upstream: no.
- Sync: keep on top of upstream's AV1 decoder factory when it changes.

### Call policies and runtime switches
- What: `CallsRuntimeSwitches` (one switch class), `CallPowerPolicy`, `CallSystemPolicy`, `AudioCallPolicy`: quieter timers,
  deadline-based livestream render loop, hidden-livestream decode suspend, local outgoing camera cap, group noise mode,
  digital AGC2, Opus complexity, Bluetooth narrowband handling, H.264 low-latency with runtime failure latch.
  Since 2026-12-16 iOS NV12 camera capture and the system voice-processing noise suppression are always on (no switches, automatic fallbacks kept); the livestream hardware-decode switch and its unused policy headers are gone.
- Where: `tgcalls/CallsRuntimeSwitches.h`, `tgcalls/Call*Policy.h`, `tgcalls/group/`, tests `tgcalls/CallPowerPolicyTest.cpp`.
- Upstream: partly. Sync: the iOS and Mac Debug Settings expose the switches (Streams & Calls).
- Reference engines (2026-12-07): the engines 13.4.0 made reachable (`GroupInstanceReferenceImpl`, `InstanceV2ReferenceImpl`,
  `InstanceV2CompatImpl`) follow the same microphone policy as the custom engines: no hardware microphone mute where
  `shouldUseHardwareMicrophoneMute()` is false (macOS), analog AGC off and digital AGC2 where `analogAgcEnabled()` is false.
  Host test `tests/mic_mute_policy_scan` fails if a `SetMicrophoneMute` call in any engine loses its guard.

### Logging and diagnostics
- What: no in-memory WebRTC log without a log path, no stderr in release, INFO only in DEBUG, call log keeps the newest half at its size cap, 64-bit timestamps in `StateLogRecord`.
- Where: `tgcalls/LogSinkImpl.cpp`, `tgcalls/platform/`.
- Upstream: yes.
- Also: the signaling lines of the 1:1 engines (`sendSignalingMessage:` / `processSignalingData:` in InstanceV2Impl, InstanceV2CompatImpl, InstanceV2ReferenceImpl, and the wasm core's `[core]` lines) go through `redactForCallLog` (`tgcalls/CallLogRedaction.h`): IP addresses shortened the way WebRTC's own logs print them (`a.b.c.x`, `h:h:h:x:x:x:x:x`), the ICE password and DTLS fingerprint values removed; candidate type, protocol, port, network id, ufrag and the fingerprint algorithm and role stay. ReflectorPort logs the reflector address with `ToSensitiveString`. Upstream logs the whole signaling JSON (both sides' public and LAN addresses) in every call log. Host test `tests/call_log_redaction/`. Upstream could take it. Sync: a new upstream log site that prints signaling or an address needs the same call; the JSON shape is unchanged, so `tools/parity/p1_diff.py` and `tools/cli/run-negotiation-tests.sh` still parse it.

### Build against the shared webrtc fork
- What: macOS builds against `klaipher/webrtc` (submodules/webrtc in the Mac app; libtg_owt.a is still the output name of core-xprojects/webrtc/webrtc/build.sh). The mac build has the TGCALLS seams like iOS (the seam-less `TGCALLS_WEBRTC_WITHOUT_TELEGRAM_SEAMS` path is gone since the 13.4.0 merge); the iOS build uses the same fork through Bazel.
- Sync: seams must exist on both sides; see `NANOGRAM-CHANGES.md` in klaipher/webrtc and klaipher/tg_owt.

### Legacy v1 calls (gone)
- Upstream removed the legacy engine (2.7.7/5.0.0) in ffbf1c8 (13.5 sync); our arm64 H.264 change went with it.
  `DarwinInterface::supportsEncoding` still decides through `DarwinCodecSupport.h` (upstream's rule).

### 1:1 screen share by protocol version

- Which path runs: `CallSessionManagerContext` (TelegramCore, CallSessionManager.swift) reverses the version list before choosing, so Mac, iOS and tdesktop calls negotiate 9.0.0 (InstanceV2Impl, separate screencast channel). 10.0.0/11.0.0 (reference impl) is a rare fallback. The user-visible change is therefore the Mac passing `isScreenCapture = true`: a Mac screen share moves from the camera video channel to InstanceV2Impl's separate screencast channel (`is_screencast`, MAINTAIN_RESOLUTION, no explicit max bitrate because `adjustBitratePreferences` caps only the outgoing video channel), the path iOS already uses for its own screen share. Expected log line: `Call: negotiated version 9.0.0, screen share mode separate-screencast-channel`.
- Thermal ladder: `videoLadderFormat`/`thermalCameraFpsCap` take `isScreen`; a screen share keeps its size and drops frame rate only (level 2: 15 fps, level 3: 10 fps), with the ladder switch on. Only the frame-rate request to the video source applies to screen captures; the Darwin camera-rate cap (`setMaximumFrameRate`) is camera-only, so capture itself is not slowed. Host test `tests/call_system_policy`.

- `tgcalls/ScreenSharePolicy.h` (host test `tests/screen_share_policy`, Bazel `screen_share_policy_test`): version to screen mode. `macos/Sources/OngoingCallThreadLocalContext.mm` passes `isScreenCapture` for `desktop_capturer_` ids in `Create` and `switchToDevice`.
- Since the 13.5 sync upstream sends a screen capture on 10/11 (and 14) itself, but on iOS only (`kIosPrivateCallScreencast`, `group/ScreencastSendParameters.h`); ours sends it on every platform: iOS with upstream's encoding, others with the settings below. `ScreenSharePolicy.h` maps 2.7.7/5.0.0 to `NotSupported` (legacy engine gone).
- `InstanceV2ReferenceImpl::setVideoCapture` (10.0.0/11.0.0): a screen capture used to fall into an empty branch and nothing was sent. It now uses the single video transceiver with content hint `kDetailed` (sets `is_screencast`), `MAINTAIN_RESOLUTION` and a 2 Mbps ceiling (camera: 1200 Kibit/s, `1200 * 1024` bps, as before).
- `InstanceV2Impl` (7/8/9/12/13) keeps its separate screencast channel; the peer treats any incoming video content as its incoming video, so it shows the screen. 14.0.0 (CompatImpl, registered on iOS and, since the 13.4.0 merge, on the Mac) still drops screen captures; 18/19 are untouched.
- Each of InstanceImpl, InstanceV2Impl and InstanceV2ReferenceImpl writes `Call: negotiated version X, screen share mode Y` to the call log when created.

### Sync with Telegram 13.2 (tgcalls c1de0882)
- What: Telegram's 13.2 engine changes, taken without their unpublished base: SCTP timer overrides read and range-checked by every SCTP-signaling engine; reflector candidate-IP resolution on by default; `removeOutgoingChannel` index fix; CompatImpl (14.0.0) honours `network_signaling_nosctp` and mutes through the sender's `encodings[0].active`.
- Why: calls with Android 14.0.0 (always nosctp) and with relays; no behaviour beyond what Telegram shipped.
- Where: `tgcalls/v2/SignalingSctpConnection.*`, `CustomParameters.h`, `ContentNegotiation.cpp`, `InstanceV2CompatImpl.cpp`, `InstanceV2Impl.cpp`, `InstanceV2ReferenceImpl.cpp`, `NativeNetworkingImpl.cpp`, `v2wasm/CallCoreHost.cpp`; host tests `v2/SignalingSctpOptionsTest.cpp`, `v2/ContentNegotiationTest.cpp` (superproject targets `signaling_sctp_options_test`, `content_negotiation_test`).
- Upstream: yes; `InstanceV2CompatImpl.cpp` is Telegram's c1de088 file plus 14.0.0's 8.0.0 wire (e245ec7, from their `hotfix/beta-compat-v14-v8-wire` branch), with only our redaction, int64 log timestamps, bounded bitrate history, audio-levels callback and debug-logging switch on top (2026-11-30; our earlier re-implementation 51dbd05 is gone).
- Sync: take Telegram's `InstanceV2CompatImpl.cpp` as it is and re-apply those five ours-only lines; keep 14.0.0 on the framing Telegram's clients use (`CompatSignalingFraming.h`), since the server pairs a 14.0.0 end with an 8.0.0 one. The three test mains (`SignalingSctpOptionsTest`, `CompatSignalingFramingTest`, `ContentNegotiationTest`) must stay excluded in `Package.swift`.

### One engine for Android too
- What: the Android line is merged in. `makeVideoSource` is upstream's two-argument form again since the 13.5 sync (upstream's Android finds a capturer's Java source from the proxy); `Descriptor` carries both the single and the two-level audio-level callbacks; WebRTC's `OnRenegotiationNeeded` waits for a quiet stable state like capture changes; the Android platform layer (`tgcalls/platform/android/`) lives here unchanged; Android-only (`WEBRTC_ANDROID`) in shared files: the video sink does not replay its last frame to a late sink, video descriptions with empty `ssrcGroups` are ignored, `InstanceV2Impl` destroys the outgoing video/screencast channels when capture changes or video turns off, and `_currentUncroppedSink` is a `shared_ptr` (the capturer holds the only other reference). Apple keeps shared behaviour. `tools/build_wasm_core.sh` (iOS genrule flags) and `tools/check_android_cmake.sh` support the wasm blob and the Android CMake list.
- Where: `tgcalls/Instance.h`, `Manager.cpp`, `MediaManager.*`, `platform/*/`, `v2/InstanceV2*Impl.cpp`, `group/GroupInstanceCustomImpl.cpp`.
- Why: one source for the three apps, so a call fix lands once.
- Upstream: no.
- Sync: per-file resolutions in docs/NANOGRAM-MERGE.md. Android CMake stays `-std=c++17`.
- Package manifest: the macOS `Package.swift` excludes `ios/` (the iOS bridge lives in the same tree; Bazel builds it, SwiftPM must not).

### Livestream decoder null guard and livestream player policies (gone)
- Upstream moved broadcast (livestream) playback out of tgcalls in 74e8614 (13.5 sync): `AudioStreamingPartPersistentDecoder`
  (our null-codec guard 4f251c4, after Mercurygram ea4c440b6), `StreamingMediaContext` and `VideoStreamingPart` (hidden-stream
  decode suspend, render loop, bounded frames per tick, skipped-part flush, VideoToolbox decode) no longer exist here.
  `group/LivestreamDecodePolicy.h` and `group/StreamRenderPolicy.h` and their host tests were unused and are deleted
  (7d58e34, 2026-12-16).
- Sync: re-apply what still matters on the app-side player (`submodules/TgVoipWebrtc/BroadcastMedia` in the app).

### Start bitrate when 1:1 video starts
- What: `InstanceV2Impl` raises the transport start bitrate to 600 kbps (camera) or 700 kbps (screen share) when outgoing video turns on or its send channel is created for a capture that is on, only if the current estimate is below that; never on renegotiation, never downward. Upstream's `adjustBitratePreferences` sets no start bitrate (InstanceV2ReferenceImpl has it commented out), so official clients start video at the current estimate, which an audio-only phase can collapse to about 90 kbps.
- Where: `tgcalls/VideoStartBitratePolicy.h` (floors, the per-channel caps `adjustBitratePreferences` sets), `tgcalls/v2/InstanceV2Impl.cpp` (`raiseStartBitrateForOutgoingVideo`, called from `setVideoCapture` and `createNegotiatedChannels`), host test `tests/video_start_bitrate_policy/` (commit 823e73b).
- Why: video started at 180p and took 4 s or more to recover on a fast link (WebRTC's initial frame dropper drops frames over 640x480 under a 500 kbps encoder target).
- Upstream: no. Legacy MediaManager (400/700 kbps) and GroupInstanceCustomImpl (400 kbps) already set a video start bitrate.
- Sync: keep if upstream still sets no start in InstanceV2Impl; the floors live in one header.

### Media-quality testbench hook
- What: `Instance::collectMediaStatsForTesting(completion)`, a virtual with a default that reports `[]`: the engine's media stats as JSON in WebRTC's RTCStats field names. InstanceV2Impl (7/8/9/12/13) builds it from its voice/video channels' `GetStats` on the worker thread; InstanceV2CompatImpl (14.0.0) and InstanceV2ReferenceImpl (10/11) return `PeerConnection::GetStats` as JSON (`tgcalls/v2/MediaStatsForTesting.h`). Only the CLI testbench (`tools/cli`, `--quality`) calls it; no app path changes.
- Where: `tgcalls/Instance.h`, `tgcalls/v2/InstanceV2Impl.{h,cpp}`, `tgcalls/v2/InstanceV2CompatImpl.{h,cpp}`, `tgcalls/v2/InstanceV2ReferenceImpl.{h,cpp}`, `tgcalls/v2/MediaStatsForTesting.h`; the CLI side in `tools/cli/` (impaired_network, media_impairment, quality_report, cli_audio, run-quality-matrix.sh, score_playout.py).
- Why: measure call audio/video quality (NetEq concealment, jitter buffer, freezes, PESQ on recorded playout) under loss and limited bandwidth before shipping engine changes.
- Since the 13.5 sync the three shared flag names are parsed once by ours and mirrored into upstream's `gGroupDred`; group mode applies them through upstream's split-aware `sfuSetNetworkParams`; `--split` refuses the impairment and quality flags.
- Upstream: no. Upstream 35ec5ab has the group-mode flags `--egress-loss`, `--ingress-loss`, `--ingress-bandwidth` (mixed with Opus DRED, on WebRTC M159); ours keeps the names and meaning, without DRED, and adds them to p2p/reflector.
- Sync: an upstream engine that replaces one of the three files must keep the override (a missing one silently reports `[]`, which the CLI prints as `stats unavailable`/`NA`). On a WebRTC upgrade, the `cricket::*ReceiverInfo` field names used by InstanceV2Impl's mapping may move.

### Audio on lossy networks: 20 ms packets and neural concealment
- What: (1) InstanceV2Impl (protocols 8.0.0, 9.0.0, 12.0.0, 13.0.0) sends Opus in 20 ms packets instead of upstream's 60 ms. (2) Every 1:1 engine (InstanceV2Impl, InstanceV2CompatImpl 14.0.0, InstanceV2ReferenceImpl 10/11) adds `WebRTC-Audio-OpusGeneratePlc/Enabled,complexity:5/` to its field trials, so NetEq conceals a lost packet with the Opus decoder, and the decoder runs libopus's deep PLC (the WebRTC fork's NANOGRAM PATCH sets the decoder complexity from the trial; nanogram-deps builds libopus with deep PLC). The custom parameter `audio_neural_plc: false` turns (2) off; the CLI knob `test_opus_packet_ms` (compiled out of the apps) overrides (1).
- Where: `tgcalls/AudioLossPolicy.h` (the packet length, the trial, the parameter name, with the testbench numbers), `tgcalls/v2/InstanceV2Impl.cpp` (field trials now set after the custom parameters are parsed), `tgcalls/v2/InstanceV2CompatImpl.cpp`, `tgcalls/v2/InstanceV2ReferenceImpl.cpp`; host test `tests/audio_loss_policy/`.
- Why: CLI testbench (PESQ wide-band, 2026-12-01): at 15% loss the peer hears an 8.0.0 call at 2.86 instead of 1.78 with 20 ms packets, and at 3.33 when the receiver also runs deep PLC; 14.0.0 goes from 2.34 to 2.97 with deep PLC. Cost: 20 ms packets are ~50 instead of ~17 packets/s, ~+16 kbit/s of headers each way and ~+9% call-process CPU on the host (what 14.0.0 already costs); deep PLC is within noise at 0% loss and ~+2% CPU at 15%.
- Upstream: no. Upstream keeps 60 ms in InstanceV2Impl on every branch (development, calls-engine, android-m159, macos/development-m159). Its development branch adds Opus DRED with `WebRTC-Audio-OpusGeneratePlc` on WebRTC M159 (`group/GroupOpusDred.h`, weights passed in at runtime); ours is the receive-side half on M123 with the weights built into libopus.
- Sync: keep. Since the 13.5 sync (M159) InstanceV2Impl and InstanceV2CompatImpl set the trial with `DeprecatedGlobalFieldTrials::Set`; InstanceV2ReferenceImpl has per-call trials (upstream's `CreateP2PFieldTrials`, DRED), wrapped by `NeuralPlcFieldTrials` in its .cpp, which answers only `WebRTC-Audio-OpusGeneratePlc` (`kOpusGeneratePlcTrialKey`/`Value`). The webrtc fork's decoder-complexity patch must be carried onto M159, where the Opus decoder also takes DRED `dnn_weights`.

### Sync with Telegram 13.5 (tgcalls 9437d612)
- What: upstream's 13.5 engine merged as a whole (branch `sync-13.5`, merge base 8d6dd4c6): WebRTC M159, the legacy engine and in-tgcalls livestream playback removed, AV1, Opus DRED (group, 10/11), iOS screencast changes, SCTP fast path, per-call field trials in InstanceV2ReferenceImpl, the CLI's split-process matrix. Details and every conflict resolution: CHANGELOG.md, Unreleased.
- Where ours now differs because of the merge: `NeuralPlcFieldTrials` (InstanceV2ReferenceImpl.cpp); our trial strings after custom-parameter parsing in InstanceV2Impl/InstanceV2CompatImpl; the 10/11 screen path on non-iOS; `configureDebugLogging` in every engine; APM policy through `BuiltinAudioProcessingBuilder`; CLI flag parsing and `ToneRenderer`/`PlayoutRenderer` selection.
- `ios/` follows Telegram-iOS 13.5's bridge (`MediaStreaming` removed; `BroadcastAudioChildModule.h`, `SharedAudioDeviceMixer`, `BroadcastAudioCoreC.h`, `BroadcastMediaC.h`, `dcsctp_registrations_test.sh` added); the app's `submodules/TgVoipWebrtc/BroadcastAudio` and `BroadcastMedia` (upstream's player) live in the app, not here.
- Layout: upstream's top-level `Tests/` is not kept (it collides with our `tests/` on case-insensitive APFS): `CameraFrameRotationTest.cpp` lives in `tests/camera_frame_rotation/`, upstream's older `Tests/` copies of ContentNegotiationTest and SignalingSctpOptionsTest are dropped (the `tgcalls/v2/` copies stay). Sync: move a file upstream adds under `Tests/` into `tests/<name>/`.
- Sync: the webrtc pin must be M159 with our patches; Android's JNI must drop its use of `AndroidContext::audioStreamTasks`/`videoStreamTasks` and the removed streaming classes.
- macOS on M159 (`nanogram`): `Package.swift` excludes `tgcalls/v2_4_0_0` (no callers, pre-M159 `int` extension ids) and searches `SharedHeaders/ffmpeg/include` for `macos/Sources/BroadcastMedia`. The Mac renderers and desktop capturer read `rtp_timestamp()`. All three match Telegram's `macos/development-m159`. Now upstream's (55fad0c0).

### macOS call-media isolation hooks
- What: the Mac app can route remote call video (and, later, audio) decoding into its sandboxed `CallsMediaHelper.xpc`. Darwin's video decoder factory is wrapped with `calls::video::wrapFactory` when `calls::video::enabled()`; every 1:1 and group engine wraps its audio decoder factory with `calls::audio::wrapFactory(factory, calls::audio::enabled())` and installs `calls::audio::makeMixer()` only when audio isolation is on.
- Where: `tgcalls/platform/darwin/DarwinInterface.mm`, `tgcalls/v2/InstanceV2Impl.cpp`, `InstanceV2ReferenceImpl.cpp`, `InstanceV2CompatImpl.cpp`, `tgcalls/group/GroupInstanceCustomImpl.cpp`, `GroupInstanceReferenceImpl.cpp`; `Package.swift` (dependency `../../packages/CallsMediaIsolation`, product `CallsRemoteVideoClient`). The switches and the helper live in the Mac app (`packages/CallsMediaIsolation`).
- Why: Telegram for macOS 13.3.0 decodes remote call media out of process by default; without these hooks the helper shipped but nothing used it.
- Upstream: yes, 6301cf7 (macos/release-283573), and the same on `macos/development-m159` (a4fbe38, 9f164b4), adapted: no `MediaManager.cpp` (legacy engine gone), our DRED-capable group decoder factory is the one wrapped, three-argument `wrapFactory` (DRED weights) in GroupInstanceCustomImpl, GroupInstanceReferenceImpl and InstanceV2ReferenceImpl, as upstream 55fad0c0.
- Sync: guards are `#if defined(WEBRTC_MAC) && __has_include("CallsRemoteAudio.hpp")` / `("CallsRemoteVideo.hpp")`; iOS defines `WEBRTC_MAC` but never has the headers, Android never defines it.

### Opus DRED with built-in weights (2026-12-05)
- What: `groupOpusDnnWeightsBuiltIn()`, DRED decided by `groupOpusDnnWeightsUsable` (available && (built in || well-formed
  blob)), only a well-formed blob passed on (`WellFormedOrNull`).
- Why: all three apps build libopus with DRED and the weights compiled in (nanogram-deps `opus/opus-options.sh`): no
  download (`messages.getVoipModels`), no join wait.
- Where: `tgcalls/group/GroupOpusDred.{h,cpp}`, `GroupOpusDredTest.cpp`; comments in `Instance.h`, `GroupInstanceImpl.h`.
- Upstream: no (needs a blob). Sync: keep; every engine's DRED decision goes through `groupOpusDnnWeightsUsable`.

### macOS: Opus DRED (2026-12-05)
- What: `TGCALLS_ENABLE_OPUS_DRED` in the Mac-only `Package.swift`, header shims `macos/shims/third_party/opus/src/include/*`,
  bridge initializers carrying the DRED parameters (group: upstream 55fad0c0's, with `useReferenceImpl`; 1:1:
  `customParameters:opusDnnWeights:`).
- Why: Telegram for macOS 13.4.0 turns DRED on; the Mac ports its group rules and the server's `audio_dred` for 1:1.
- Upstream: Telegram copies the opus headers to `SharedHeaders/libopus/webrtc`; we forward them. Sync: drop the shims if
  the Mac build ships the headers at that path.

### Crash fixes from Telegram for macOS 13.4.0 (2026-12-06)
- What: six commits from Telegram's macOS line (tgcalls `loom/beta-sync-2026-11-27`, pin 55fad0c0) that are not on the
  iOS 13.5 line we are based on (9437d612) or on `development`: recording restarts with playout on an output-device change
  (dae910e), NALU length checks in the Darwin HEVC rewriter (425af3e), Mac video views without Metal (b328ce7), screen-share
  frames that round to 0 px dropped (55fad0c), the 1:1 incoming video sink list under a mutex (4d3f50e), `api/scoped_refptr.h`
  included instead of forward-declared (b676377). Merged with 55fad0c0 in b1a11534; the cherry-picks are superseded.
- Why: crash fixes Telegram ships in macOS 13.4.0; the shared files reach iOS and Android too.
- Where: `tgcalls/AudioDeviceHelper.cpp`, `tgcalls/platform/darwin/h265_nalu_rewriter.cc`,
  `tgcalls/platform/darwin/VideoMetalViewMac.mm`, `tgcalls/desktop_capturer/DesktopCaptureSourceHelper.cpp`,
  `tgcalls/v2/InstanceV2Impl.cpp`, `tgcalls/Instance.h`, `tgcalls/group/GroupInstanceImpl.h`,
  `tgcalls/FakeAudioDeviceModule.h` (ours 91420b7, 392e328, 5e93391, 8b7e6b0, d934291, 25f596f).
- Upstream: yes, Telegram's own commits, unchanged except 4d3f50e's M159 renames.
- Sync: the hunks are upstream's now; when the iOS line or `development` takes them, take upstream's side. Check with
  `git diff 55fad0c0 HEAD -- <the files above>`: AudioDeviceHelper.cpp, h265_nalu_rewriter.cc and FakeAudioDeviceModule.h
  are identical, InstanceV2Impl's `VideoSinkImpl` is identical, and every other line shown is one of ours.

### Telegram for macOS 13.4.0 merge (55fad0c0)
- What: live captions (call audio tap in `macos/Sources/CallAudioTap`), the macOS reference group engine (`GroupInstanceReferenceImpl`, `InstanceV2CompatImpl` built on the Mac), Telegram's ScreenCaptureKit, legacy broadcast removal; `wrapFactory` with the DRED weights argument.
- The screen-share picker is upstream's (`DesktopCaptureSourceViewMac` over webrtc's `DesktopCaptureSourceManager`); our SCShareableContent listing and SCScreenshotManager tiles (H28, `ScreenCaptureKitSources`) are dropped under the always-take-upstream rule (see CHANGELOG). Where ours differs: the H28 fixes listed under "macOS platform layer"; Opus weights are built into libopus (the weights blob argument stays nil from the Mac app); 1:1 and group initializers keep our selectors that forward the old defaults.
- Upstream: yes, all of it. Sync: the Mac app's `CallsMediaIsolation` package must provide the three-argument `wrapFactory`.

### Interruption end only restarts the audio unit after a real interruption (2026-12-15)
- What: `AudioDeviceIOS::HandleInterruptionEnd` (iOS) keeps the running voice-processing unit when no interruption began
  (`is_interrupted_` false), re-reading the session format through `HandleSampleRateChange()` and `UpdateAudioUnit`.
  Upstream restarts the unit on every end event, and `RTCAudioSession` posts one on every app activation. After a real
  interruption the restart (WebRTC-Audio-iOS-Holding's workaround) is unchanged.

### Call quality line in the log (2026-12-15)
- What: a 1:1 call (`InstanceV2Impl` and `InstanceV2CompatImpl`) logs `Call stats: ...` every 5 seconds and when it stops (new, upstream logs none). `concealed` counts audible concealment only, `silent` the rest; `peer muted` follows the other side's last media state. `InstanceV2CompatImpl` also writes the `turn`/`p2p` route into its state records, as the other engines do (2026-12-28). Its final line repeats the last sample, because `GetStats` is asynchronous and `stop()` closes the connection at once. Tests: `tests/call_stats_line`.

### macOS screen-share picker and share on ScreenCaptureKit only (2026-12-19, 1bb43c8, d08746c)
- What: the Mac picker tiles come from `SCScreenshotManager` (`ScreenCaptureKitThumbnailer`, one image per tick at tile size, one request in flight, shared `SCShareableContent` cache) and the live preview from one `SCStream` (`ScreenCaptureKitCapturer`). The display and window list uses `CGGetActiveDisplayList` and webrtc's `GetWindowList`. `DesktopSharingCapturer.mm` is ScreenCaptureKit only: the legacy `DesktopCaptureSourceHelper` renderer is gone, an uncreatable capturer is a fatal-error callback, and the defaults keys `TGCallsDisableScreenCaptureKit` and `tgcalls.useLegacyScreenCapture` do nothing.
- Why: the Mac WebRTC build drops the screen and window capturers that call `CGDisplayStream*`, `CGWindowListCreateImage*` and `CGDisplayCreateImage` (obsoleted in macOS 15), so the library can build for macOS 26 (webrtc 1987226). A tile-sized ScreenCaptureKit image replaces a full-resolution window grab per tile.
- Where: `tgcalls/platform/darwin/` (`ScreenCaptureKitThumbnailer.{h,mm}`, `ThumbnailCapturePolicy.h`, `DesktopSharingFallbackPolicy.h`, `ScreenCaptureKitConfiguration.{h,mm}`, `DesktopSharingCapturer.mm`), `tgcalls/desktop_capturer/DesktopCaptureSourceHelper.cpp` and `DesktopCaptureSourceManager.cpp` (`WEBRTC_MAC` branches).
- Upstream: no. The picker stays on ScreenCaptureKit through the next upstream sync: the `DesktopSharingCapturer` rewrite is a deliberate divergence from upstream's capturer, not something to take back from an upstream merge.
- Sync: keep our `DesktopSharingCapturer.mm`, `ScreenCaptureKitThumbnailer` and the two `WEBRTC_MAC` branches; re-check that no upstream change brings back `DesktopCaptureSourceHelper` rendering. Tests: `tests/thumbnail_policy`, `tests/desktop_sharing_fallback`, `tests/source_guards/test_no_legacy_capture.py`.

### Call video view releases its pooled buffer on format errors (2026-12-19, d2effd8)
- What: `VideoSampleBufferView.mm` (and the same copy check in `VideoSampleBufferViewMac.mm`) releases the owned pooled pixel buffer and the format description when `CMVideoFormatDescriptionCreateForImageBuffer` fails, and drops a frame whose pixel copy failed. `maxBufferCount` is passed as `kCVPixelBufferPoolMinimumBufferCountKey`, so it is a pool minimum.
- Why: one leaked pool buffer per failed frame, and stale pool content shown after a failed copy.
- Where: `tgcalls/platform/darwin/VideoSampleBufferView.mm`, `VideoSampleBufferViewMac.mm`.
- Upstream: yes (a plain leak fix). Sync: re-apply the release on the error path if upstream rewrites the view.

### One noise suppressor in group calls; RNNoise optional (2026-12-28)
- What: both group engines keep WebRTC's suppressor off while RNNoise works and follow the toggle on a live call; `TGCALLS_GROUP_RNNOISE` (default 1) at 0 builds the capture processor without RNNoise, for the speaking level only.
- Where: `group/GroupInstanceReferenceImpl.cpp`, `group/GroupInstanceCustomImpl.cpp`, `group/GroupAudioCapturePostProcessor.*`, `ChannelManagerTest.cpp`. The macro is set by `submodules/TgVoipWebrtc/BUILD` of klaipher/nanogram; `Package.swift` and the CMake builds keep the default.
- Upstream: no. Sync: keep the macro guards and the direct switch of the processing module on macOS.

### H.265 call encoder: expected frame rate from the call (2026-12-28)
- What: `TGRTCVideoEncoderH265` passes the codec settings' `maxFramerate` and each `setBitrate:framerate:` rate to
  `kVTCompressionPropertyKey_ExpectedFrameRate`, as the H.264 encoder does, on every session (before, it was never
  set: a fixed 25 sat behind low-latency rate control, which is off).
- Where: `platform/darwin/TGRTCVideoEncoderH265.mm`, `platform/darwin/TGRTCVideoRecovery.h`,
  `tests/video_recovery_policy/`.
- Upstream: no.
- Sync: keep on top of upstream's H.265 encoder. Check: no literal frame rate is set on the compression session.

### Calls: DRED on demand and direct screen-share frames (2026-12-28)
- What: two runtime switches, off by default. DRED on demand for the P2P Opus encoder factory; 420f screen frames handed to
  the encoder without the I420 round trip, with a bound on held capture buffers (copies of the same format past it).
- Where: `CallsRuntimeSwitches.h`, `group/GroupOpusDred.{h,cpp}`, `v2/InstanceV2ReferenceImpl.cpp`,
  `platform/darwin/CustomExternalCapturer.{h,mm}`, `CaptureFramePolicy.h`, `ScreenFrameBuffers.h`, `tests/screen_frame_buffers/`, `DarwinVideoSource.mm`, `TGRTCCVPixelBuffer.h`,
  `ios/Sources/OngoingCallThreadLocalContext.mm` and its public header, `tests/capture_frame_policy/`.
- Upstream: no.
- Sync: with a switch off, the factory sets nothing new and `passPixelBuffer` takes the copying path. Keep the
  `isDirectScreenFrame` crop branch in `DarwinVideoTrackSource::OnCapturedFrame` on top of upstream's adaptation.

### Stricter reading of call and broadcast data (2026-12-30)
- What: `json11::Json::int_value()` clamps to `int`'s range; `Signaling.cpp` converts numbers with a saturating helper; `gunzipData` refuses a stream that does not reach its end; the reflector's framing and the broadcast parsers read through spans and limits.
- Where: `tgcalls/third-party/json11.cpp`, `tgcalls/v2/{Signaling,RawTcpSocket,ReflectorPort}.cpp`, `tgcalls/v2wasm/CallCoreHost.cpp`, `tgcalls/utils/gzip.cpp`, `macos/Sources/Broadcast{Media,Audio}/`, `{ios,macos}/Sources/OngoingCallThreadLocalContext.mm`.
- Upstream: no. Sync: keep ours when one of these files is taken from upstream.

### Current WebRTC interfaces, every warning an error (2026-12-30)
- What: no deprecated call in the compiled sources; codec factories override `QueryCodecSupport` with the resolution; no
  code for systems older than iOS 26 and macOS 26; `-Wall -Wextra` with every warning an error except unused parameters.
- Why: Nanogram builds this tree with warnings and deprecations as errors.
- Upstream: upstream moves the same calls over time; take its side on conflict, keep `LogSinkImpl.h`'s helpers.
