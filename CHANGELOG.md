# tgcalls (Nanogram fork) changelog

Branch `nanogram-shared`, shared by Nanogram for iOS and Nanogram for macOS. Base: Telegram's iOS line `telegram-ios-dev` (2bc227de).

Newest first. Fork-only commits, grouped by day; entries for new work go on top under `## Unreleased`, then are
moved under their date when the app repositories pin them.

## Unreleased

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

