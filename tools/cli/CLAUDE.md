# tgcalls CLI Test Tool

In-process test harness for tgcalls. See the root `CLAUDE.md` for build instructions, top-level CLI usage, and the CLI options reference.

## Supported Versions

| Version | Implementation | Notes |
|---|---|---|
| `14.0.0` | `InstanceV2CompatImpl` | WebRTC PeerConnection speaking V2Impl's channel protocol, in 8.0.0's framing: the server serves it against an `8.0.0` end (see `submodules/TgVoipWebrtc/CLAUDE.md`) |
| `13.0.0` (default) | `InstanceV2Impl` | Also: 7.0.0, 8.0.0, 9.0.0, 12.0.0 |
| `11.0.0` | `InstanceV2ReferenceImpl` | Also: 10.0.0. Uses WebRTC PeerConnection |
| `5.0.0` | `InstanceImpl` (v1) | Also: 2.7.7. Legacy |

## Architecture (P2P/Reflector)
- Two `tgcalls::Instance` objects (caller + callee) created via `Meta::Create(version, ...)`
- Signaling bridged via `SignalingBridge` with configurable drop rate and delay
- Group participant logs (`/tmp/tgcalls_group_p<id>_<pid>.log`) are written at stop and unlinked after validation; set `TGCALLS_CLI_KEEP_LOGS=1` to keep them (added 2026-09-17).
- `--video` in p2p/reflector mode attaches a `tgcalls::VideoCaptureInterface::Create(threads, ...)` to BOTH descriptors (`descriptor.videoCapture`, the iOS join-time path: camera already on when the call is created). Added 2026-09-17 to reproduce the 18/19 start-glare renegotiation loop; a healthy video call shows 2 `Calling SetLocalDescription` in the `--log-file` for 11.0.0 (one per side since the 2026-10-12 one-round negotiation; 4 for 18/19), no `SetLocalDescription failed`, one `Creating data channel`. Combine with `--delay 100-300` for field-like signaling latency.
- `--video-late-caller-ms N` / `--video-late-callee-ms N` attach that side's capture N ms after the instances are created (the other side gets none unless it has its own value): the Android app's shape, where the camera reaches the engine while the first offer is in flight. `run-negotiation-tests.sh` (2026-10-12) uses them with `network_reference_immediate_capture_renegotiation` to reproduce the late-camera DTLS failure and pins the one-round negotiation (see the tgcalls `CLAUDE.md`).
- `--video-late` attaches the same captures mid-call via `setVideoCapture` (callee at 3 s, caller at 5 s). With either flag both instances get a `FakeVideoSink` (`setIncomingVideoOutput`) and the summary prints the decoded frames each side received; `remoteMediaStateUpdated` is counted per side. Both are informational, not pass criteria.
- `FakeAudioDeviceModule` with `SineRecorder` (440Hz tone) and `NoOpRenderer` (audio discarded; validation via BWE). With `--quality`, `--record-playout` or `--audio-source`: `SourceRecorder` (sine or WAV loop) and `PlayoutRenderer` (optional WAV), both paced on a 10 ms wall-clock grid (`cli_audio.cpp`; the plain ones sleep 10 ms after each callback and drift)
- `FakeInterface` platform implementation (pure C++, no iOS/ObjC deps)
- Stats log validation: both caller and callee write `config.statsLogPath` with bitrate records; non-empty log with at least one non-zero BWE value is a success condition
- On failure, full tgcalls internal logs (caller + callee) are dumped to stdout via `config.logPath`

## Media-quality testbench (p2p/reflector; impairment also in group mode)

`--drop-rate`/`--delay` touch only SIGNALING. These touch MEDIA: every UDP datagram a side sends
(RTP, RTCP, STUN, DTLS, reflector-tagged) goes through a seeded model before it reaches the kernel.

- Flags (rates are 0..1 or `N%`; bandwidth in bit/s, `300k`/`1.5M` accepted, IP+UDP headers counted):
  `--ingress-loss R` (each impaired side's uplink), `--egress-loss R` (its downlink),
  `--ingress-bandwidth BPS`, `--egress-bandwidth BPS`, `--media-burst N` (two-state Gilbert loss,
  mean burst N packets, average still R; <= 1 = independent loss), `--media-delay MS` and
  `--media-jitter MS` (uplink; uniform 0..jitter extra, never reorders), `--media-queue-ms MS`
  (the cap's tail-drop queue, default 250), `--impair-side caller|callee|both` (default both),
  `--impair-seed N` (default 1; same seed, same loss pattern), `--impair-rtp-only` (STUN/DTLS pass
  untouched). Names and meaning of the first three follow upstream 35ec5ab (group mode there), no
  DRED. Direction caller->callee = [caller uplink, callee downlink]; so `--ingress-loss 0.15` alone
  gives each direction 15 %, and `--ingress-loss 0.1 --egress-loss 0.1` gives 19 %.
- How it is injected (no engine change): `impaired_network.cpp` builds a `tgcalls::Threads` per
  side whose network thread runs `ImpairedSocketServer` (wraps `PhysicalSocketServer`; datagram
  sockets become `ImpairedSocket`, an `AsyncSocketAdapter` whose `SendTo`/`Send` drop, send, or
  post a delayed send on the network thread). main.cpp assigns the side's threads to
  `StaticThreads::getThreads()` right before `Meta::Create` for that side; every v2 engine
  (7.0.0+) reads it once in its constructor. Legacy 2.7.7/5.0.0 read the static lazily and are
  refused with `--quality`. TCP sockets are not impaired. The pure decisions (loss, burst, queue,
  delay, packet class) are `media_impairment.{h,cpp}`.
- Group mode: the same loss/bandwidth/delay flags go to the Go SFU's per-participant
  simulators once everyone is connected (`GoSfu_SetNetworkParams`: ingress = participant->SFU,
  egress = SFU->participant). Burst loss, `--impair-side` and `--impair-rtp-only` are p2p only;
  `--quality`, `--record-playout` and `--audio-source` are p2p/reflector only.
- `--quality` (implied by any impairment flag): per-side threads even at 0 %, the 10 ms-paced
  audio ends below, and at the end one line per metric family, `QUALITY <side> <family> k=v ...`:
  `run config`, `audio-neteq` (concealed_ratio = concealedSamples / totalSamplesReceived,
  concealment_events, accel/decel samples), `audio-jitter` (jitter_buffer_ms = jitterBufferDelay /
  jitterBufferEmittedCount), `audio-rtp`, `audio-bitrate` (recv/send/target kbps over the time since
  established), `audio-steady` / `video-steady` (the same counters from `--quality-warmup S`
  seconds in, default 3, to the end: use these, the whole-call numbers include the start-up
  silence NetEq conceals before the first packet), `video` (frames, fps_avg, freezes, freeze_s,
  resolution, qp_avg), `video-rtp`, `impairment-out` (what the model did to that side's sends, by
  packet class). `<side>` is the RECEIVING side for audio/video lines and the SENDING side for
  `impairment-out`. Stats come from `Instance::collectMediaStatsForTesting` (test-only engine
  hook: InstanceV2Impl maps its channels' `GetStats`, the PeerConnection engines return
  `GetStats` JSON); `QUALITY <side> stats unavailable` means it timed out (3 s).
- `--record-playout DIR`: `caller-sent.wav`, `callee-sent.wav` (what each microphone sent),
  `caller-played.wav`, `callee-played.wav` (what each fake speaker played), 48 kHz mono 16-bit,
  from playout start (so they begin with silence). Score `caller-sent` against `callee-played` and
  the reverse. `--audio-source FILE.wav` (48 kHz, 16-bit, mono or stereo, looped) replaces the
  440 Hz sine; macOS `say -o speech.wav --file-format=WAVE --data-format=LEI16@48000 "..."` makes
  one. Score speech, not the sine.
- `score_playout.py REF.wav DEG.wav [--skip S]`: aligns by cross-correlation and prints
  `SCORE lag_ms= seconds= snr_db= pesq_wb=`; PESQ (P.862.2 wide-band) needs `numpy` and `pesq`
  (`python3 -m venv ~/.cache/tgcalls-bench && ~/.cache/tgcalls-bench/bin/pip install numpy pesq`),
  else NA. ViSQOL has no pip/brew package on macOS; `score_run()` in the matrix script is the hook.
- `run-quality-matrix.sh [-d 20] [-j 2] [-o DIR] [--versions ..] [--losses ..] [--bandwidths ..]
  [--burst N] [--delay MS] [--jitter MS] [--video] [--python PY] [--no-score]`: versions
  8.0.0/13.0.0/14.0.0 x loss 0/5/15/30 % x bandwidth unlimited/300 kbit/s by default, a speech clip
  from `say`, both directions recorded and scored; `DIR/quality.csv` has one row per run and
  receiving side (steady concealment, loss, jitter buffer, bitrates, video, PESQ, lag, log path).
- Reading the numbers: 8.0.0/13.0.0 send 60 ms Opus packets (~20/s), 14.0.0 20 ms (~50/s), so a
  20 s call is only ~400 audio packets for V2Impl; at 5 % the loss figure itself varies by a few
  points run to run. Fix `--impair-seed` and compare engines on the same seed, or repeat seeds.
  The fake camera's picture (tint + sweeping bar) encodes to ~35-40 kbit/s even at 720p, so a
  300 kbit/s cap does not starve video; use a lower cap to see video react.
- Tests: `tests/media_impairment/run.sh` (host clang) and the Bazel cc_test
  `//submodules/TgVoipWebrtc/tgcalls/tools/cli:media_impairment_test` (same source,
  `media_impairment_test.cpp`): rates, burst lengths, the queue, delay/jitter order, path
  composition, scopes, parsers, the quality parser and the steady window.

## Architecture (Group)
- N participants using `GroupInstanceCustomImpl` and/or `GroupInstanceReferenceImpl` connect to an in-process Go SFU
- SFU uses Pion's low-level APIs (pion/ice, pion/dtls, pion/srtp, pion/sctp) — NOT PeerConnection
- ICE: lite mode, loopback-only, UDP host candidates on 127.0.0.1. SFU uses `Dial` (controlling) for CustomImpl clients and `Accept` (controlled) for PeerConnection clients
- DTLS: SFU acts as DTLS client (setup=active); GroupNetworkManager hardcodes SSL_SERVER for the tgcalls client
- SRTP: AES-256-GCM (negotiated via DTLS-SRTP; GroupNetworkManager requires GCM suites)
- SCTP: over DTLS, accepts data channel from client, reads Colibri messages, sends `ActiveVideoSsrcs` notifications
- RTP forwarding: audio RTP forwarded to all others unconditionally; video RTP forwarded only to receivers that have requested video from that sender (via `ReceiverVideoConstraints`)
- SSRC tracking: SFU maintains `ssrcRegistry map[uint32]ssrcInfo` with kind (audio/video/video-rtx) and simulcast layer index, exposed via `GoSfu_QuerySsrc` and `GoSfu_QueryVideoSsrcs` CGo exports
- SSRC discovery: video SSRCs are broadcast via `ActiveVideoSsrcs` (the test app's `dataChannelMessageReceived` callback consumes them and calls `setRequestedVideoChannels`). Audio SSRCs are discovered by `GroupInstanceReferenceImpl` from the RTP packets WebRTC's demuxer drops (`OnUnDemuxableRtpPacket` seam; mid=0 is sendonly and payload-type demuxing is off, so an SSRC without its own m-line is always dropped) — same shape CustomImpl uses (`receiveUnknownSsrcPacket` → `_requestMediaChannelDescriptions`). The legacy `ActiveAudioSsrcs` data-channel message has been removed.
- Video SSRC groups: parsed from join payload `"ssrc-groups"` field (SIM + FID semantics), stored per participant
- Colibri video constraints: SFU parses `ReceiverVideoConstraints` from receivers, sends `SenderVideoConstraints` back to senders with `idealHeight`, and sends proactive PLI to trigger keyframes when a receiver first requests video
- RTCP feedback: SFU demuxes SRTCP from the shared ICE transport (RFC 5761: byte[1] >= 200 && < 224), decrypts with per-participant SRTCP contexts, parses PLI/FIR, and forwards as new PLI to the sender. NACK is terminated (not forwarded).
- Audio validation: `audioLevelsUpdated` callback tracks remote audio levels; success requires every participant to receive audio from at least one other participant (remote SSRC != 0, level > 0.05). The 440Hz sine tone arrives at ~0.126 level after SFU forwarding.
- Video validation: `FakeVideoSink` (implements `rtc::VideoSinkInterface<VideoFrame>`) counts decoded frames per remote endpoint; success requires every participant to receive ≥1 frame from every other
- Video signaling flow: SFU broadcasts `ActiveVideoSsrcs` over data channel → `dataChannelMessageReceived` callback fires in the app → app calls `setRequestedVideoChannels` → CustomImpl creates `IncomingVideoChannel` / ReferenceImpl adds recvonly video transceiver → both send `ReceiverVideoConstraints` → SFU sends `SenderVideoConstraints` + proactive PLI → sender produces keyframe → receiver decodes. `requestVideoFromEndpoints()` (group_participant.cpp) is the single request path: it accumulates the FULL requested set in `ParticipantState::requestedVideoChannels` and resends all of it on every call, because both engines treat the list as the complete set and drop endpoints missing from it. With `--early-video-request` the same helper runs right after `emitJoinPayload` for every already-joined participant (SSRCs via `GoSfu_QueryVideoSsrcs`), reproducing the real app's order — request before join response, before the data channel — which the `ActiveVideoSsrcs`-driven path never exercises (the broadcast fires 500 ms after the data channel is up)
- `dataChannelMessageReceived` callback: added to `GroupInstanceDescriptor`, forwards all incoming Colibri data channel messages to the application. Used by the CLI test tool to react to `ActiveVideoSsrcs` and dynamically set up video channels — mirrors the real Telegram app's reactive flow
- `FakeAudioDeviceModule` with `SineRecorder` (440Hz tone) and `NoOpRenderer` — same as P2P mode
- `FakeInterface` (`tgcalls/platform/fake/FakeInterface.cpp`) wraps the builtin video encoder/decoder factories so `GetSupportedFormats()` comes back in the iOS platform order — two H264 entries (packetization-mode 1, the constrained-baseline one kept), VP8, VP9 profile 0. PeerConnection assigns dynamic payload types by walking that list (96, 98, 100, ... with RTX at +1), so the ORDER decides which codec sits on which number; the raw builtin host order lists five H264 profiles and lands one on PT 104 by coincidence, which is exactly the number the group-call convention uses for H264 and hid a ReferenceImpl bug for the device (where PT 104 was H265). `--builtin-codec-order` restores the raw order for comparison
- `churnVideoSinks()` (group_participant.cpp, `--video-sink-churn`) replaces every participant's incoming sinks via `addIncomingVideoOutput` and releases the old ones, mirroring the app recreating tile views on quality changes; the engine must only ever hold weak references (a raw sink pointer left on the track crashes on the next frame)
- `dropAllVideoRequests()` / `rerequestAllVideo()` (group_participant.cpp, `--video-rerequest`): after frames flow, every participant's SFU egress gets a 150 ms delay (`GoSfu_SetNetworkParams`), then five rounds of `setRequestedVideoChannels({})` followed a second later by the full accumulated set again, sinks kept throughout. Validation requires every sink's frame count to grow past the value recorded at the last drop ("Video after re-request: N/M stalled", must be 0). The delay is load-bearing: on the in-process SFU the streams stop before the renegotiation lands, whereas on a real network the packets forwarded before the SFU read the empty `ReceiverVideoConstraints` are still arriving while the receive streams are torn down; that in-flight packet is what used to create a default receive stream on the abandoned transceiver's channel and freeze the tile on re-request. The window is sub-millisecond at the harness's packet rates, so the reproduction needs `--reference-participants 6` (both unfixed runs failed 1/30; three participants passed by luck).
- `FakeVideoTrackSource` generates 1280x720 I420 frames at 30fps with per-participant color tint and frame counter (720p needed for 3 simulcast layers; 640x360 only allows 2 per WebRTC's `kSimulcastFormats`)
- Two ways a participant feeds outgoing video (`VideoFeed` in group_participant.h): `Source` — `descriptor.getVideoSource` returning the `FakeVideoTrackSource` above (the CLI's original shortcut, no app uses it); `CaptureAtJoin` / `CaptureLate` (`--video-via-capture` / `--video-via-capture-late`) — a real `tgcalls::VideoCaptureInterface::Create(threads, "<id>")`, handed over as `descriptor.videoCapture` or via `setVideoCapture()` after the join response, exactly as the iOS wrapper does. For that to produce frames on the host, the fake platform implements `makeVideoSource` (a `FakePlatformVideoSource`: plain adapted source, pushed into) and `makeVideoCapturer` (`FakeVideoCapturer`: 1280x720 @ 30 fps, tint from `deviceId`, a sweeping bar for motion, also feeds the uncropped preview sink) in `tgcalls/platform/fake/FakeVideoCapturer.{h,cpp}`. Both used to return nullptr, which is why `setVideoCapture` could be a no-op in the reference engine without any test noticing.
- `--request-own-video`: `requestVideoFromEndpoints()` appends the participant's own endpoint to every request (the SFU's `ActiveVideoSsrcs` never names the receiver, but the app's roster includes the local participant and is handed to the engine unfiltered) and registers a sink for it. Validation reads `GoSfu_QueryRequestedLayer(receiver, receiver)` before the SFU is destroyed (`ParticipantState::sfuSelfRequestedLayer`) — any value ≥ 0 means the engine let a self-request through — and, for Capture* feeds, requires the own-endpoint sink to have received preview frames (`videoViaCapture` outlives the released `videoCapture`). The own-endpoint sink is never counted as a received pair.
- Group mode source: `submodules/TgVoipWebrtc/tgcalls/tools/cli/group_mode.cpp`
