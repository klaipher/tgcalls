// Source scan: every hardware microphone mute call in the group and v2 engines sits behind
// audiopolicy::shouldUseHardwareMicrophoneMute(), and every engine that builds an audio processing config or
// capture source applies the digital gain / analog AGC policy. Reads the sources next to this test.
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

#define CHECK_TRUE(cond)                                                  \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
            g_failures++;                                                 \
        }                                                                 \
    } while (0)

std::string sourceRoot() {
    std::string file = __FILE__;
    for (int i = 0; i < 3; i++) {
        auto slash = file.find_last_of('/');
        if (slash == std::string::npos) {
            return "";
        }
        file = file.substr(0, slash);
    }
    return file + "/tgcalls/";
}

std::vector<std::string> readLines(const std::string &path, bool &ok) {
    std::ifstream in(path);
    ok = in.good();
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) {
        lines.push_back(line);
    }
    return lines;
}

bool contains(const std::string &text, const char *needle) {
    return text.find(needle) != std::string::npos;
}

const char *kEngines[] = {
    "group/GroupInstanceCustomImpl.cpp",
    "group/GroupInstanceReferenceImpl.cpp",
    "v2/InstanceV2Impl.cpp",
    "v2/InstanceV2ReferenceImpl.cpp",
    "v2/InstanceV2CompatImpl.cpp",
};

void TestEveryMicrophoneMuteIsBehindThePolicy() {
    int calls = 0;
    for (const char *engine : kEngines) {
        bool ok = false;
        const auto lines = readLines(sourceRoot() + engine, ok);
        CHECK_TRUE(ok);
        for (size_t i = 0; i < lines.size(); i++) {
            if (!contains(lines[i], "SetMicrophoneMute(")) {
                continue;
            }
            calls++;
            bool guarded = false;
            for (size_t back = 0; back <= 12 && back <= i; back++) {
                if (contains(lines[i - back], "shouldUseHardwareMicrophoneMute()")) {
                    guarded = true;
                    break;
                }
            }
            if (!guarded) {
                std::printf("unguarded SetMicrophoneMute: %s:%zu\n", engine, i + 1);
            }
            CHECK_TRUE(guarded);
        }
    }
    CHECK_TRUE(calls >= 4);
}

void TestEveryEngineAppliesTheGainPolicy() {
    for (const char *engine : kEngines) {
        bool ok = false;
        const auto lines = readLines(sourceRoot() + engine, ok);
        CHECK_TRUE(ok);
        std::string all;
        for (const auto &line : lines) {
            all += line + "\n";
        }
        CHECK_TRUE(contains(all, "#include \"AudioCallPolicy.h\""));
        CHECK_TRUE(contains(all, "#include \"CallAudioWebRtc.h\""));
        CHECK_TRUE(contains(all, "audiopolicy::applyDigitalMicGain("));
        CHECK_TRUE(contains(all, "audiopolicy::analogAgcEnabled()"));
    }
}

} // namespace

int main() {
    TestEveryMicrophoneMuteIsBehindThePolicy();
    TestEveryEngineAppliesTheGainPolicy();
    if (g_failures == 0) {
        std::printf("mic_mute_policy_scan: all passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
