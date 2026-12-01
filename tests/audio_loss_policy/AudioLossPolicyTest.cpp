#include "AudioLossPolicy.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace tgcalls;

static int failures = 0;

#define EXPECT(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

int main() {
    // 20 ms, not upstream's 60: the testbench numbers in AudioLossPolicy.h depend on it.
    EXPECT(audioloss::kOutgoingOpusPacketMs == 20);
    // Opus encodes 10/20/40/60 ms frames; the packet length must be one of them.
    EXPECT(audioloss::kOutgoingOpusPacketMs == 10 || audioloss::kOutgoingOpusPacketMs == 20 ||
           audioloss::kOutgoingOpusPacketMs == 40 || audioloss::kOutgoingOpusPacketMs == 60);
    // The trial is appended to a field-trial string: "Name/Value/" with the WebRTC fork's complexity parameter
    // at libopus's deep-PLC threshold (5).
    EXPECT(std::strcmp(TGCALLS_OPUS_NEURAL_PLC_TRIAL, "WebRTC-Audio-OpusGeneratePlc/Enabled,complexity:5/") == 0);
    // The key/value pair InstanceV2ReferenceImpl answers from its own field trials is the same trial.
    {
        char joined[128];
        std::snprintf(joined, sizeof(joined), "%s/%s/", audioloss::kOpusGeneratePlcTrialKey, audioloss::kOpusGeneratePlcTrialValue);
        EXPECT(std::strcmp(joined, TGCALLS_OPUS_NEURAL_PLC_TRIAL) == 0);
    }
    EXPECT(std::strcmp(audioloss::kNeuralPlcParameter, "audio_neural_plc") == 0);
    if (failures == 0) {
        std::printf("AudioLossPolicyTest: all passed\n");
    }
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
