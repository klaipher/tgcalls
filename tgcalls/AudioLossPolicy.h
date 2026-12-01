#ifndef TGCALLS_AUDIO_LOSS_POLICY_H
#define TGCALLS_AUDIO_LOSS_POLICY_H

namespace tgcalls {
namespace audioloss {

// How 1:1 calls hold up when audio packets are lost. Measured with the CLI testbench
// (tools/cli/run-quality-matrix.sh, PESQ wide-band, 20 s calls, 8 runs per cell, 2026-12-01).

// Opus packet length InstanceV2Impl sends (protocols 8.0.0, 9.0.0, 12.0.0, 13.0.0). Upstream sends 60 ms;
// a lost 60 ms packet takes three times the audio a 20 ms one does, and in-band FEC and concealment
// cover short gaps far better. At 15% loss what the peer hears goes from PESQ 1.78 to 2.86 (2.70 -> 3.33 with
// neural PLC on the receiver). Cost: about 50 instead of 17 packets/s, ~+16 kbit/s of headers each way and
// ~+9% call-process CPU on the host, the same as 14.0.0 (PeerConnection's 20 ms default) already costs.
// Only the sender decides its packet length; every Opus decoder takes any length, so this is compatible
// with every peer.
constexpr int kOutgoingOpusPacketMs = 20;

// Receive-side concealment: WebRTC-Audio-OpusGeneratePlc makes NetEq ask the Opus decoder for the lost audio
// instead of its own expansion, and `complexity:5` (the WebRTC fork's NANOGRAM PATCH in audio_decoder_opus.cc)
// sets the decoder complexity at which libopus runs its deep PLC (FARGAN, built in by shared/opus/opus-options.sh).
// At 15% loss: 14.0.0 PESQ 2.34 -> 2.97, 8.0.0 at 20 ms 2.86 -> 3.33; at 60 ms packets it adds little (deep PLC
// covers gaps up to 80 ms). Host CPU: within noise at 0% loss, ~+2% at 15%.
#define TGCALLS_OPUS_NEURAL_PLC_TRIAL "WebRTC-Audio-OpusGeneratePlc/Enabled,complexity:5/"
// The same trial as a key and value, for an engine that answers its own FieldTrialsView (InstanceV2ReferenceImpl
// since WebRTC M159, whose calls no longer read the process-wide string).
constexpr const char *kOpusGeneratePlcTrialKey = "WebRTC-Audio-OpusGeneratePlc";
constexpr const char *kOpusGeneratePlcTrialValue = "Enabled,complexity:5";

// The custom parameter that turns the neural concealment off ("audio_neural_plc": false; read with
// getCustomParameterBoolDefaultTrue, so absent means on). Telegram's server never sends it; it exists for the
// CLI A/B and as a rollback point.
constexpr const char *kNeuralPlcParameter = "audio_neural_plc";

} // namespace audioloss
} // namespace tgcalls

#endif
