#include "CallStatsLine.h"

#include <cstdio>
#include <string>

namespace {

int g_failures = 0;

#define CHECK_TRUE(cond)                                                  \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
            g_failures++;                                                 \
        }                                                                 \
    } while (0)

using namespace tgcalls::callstats;

CallStatsSample makeSample() {
    CallStatsSample s;
    s.hasReceive = true;
    s.packetsReceived = 1000;
    s.packetsLost = 12;
    s.jitterMs = 18;
    s.totalSamples = 480000;
    s.concealedSamples = 4800;
    s.concealmentEvents = 7;
    s.hasSend = true;
    s.sendPacketsLost = 3;
    s.sendFractionLost = 0.05f;
    s.rttMs = 42;
    s.sendBandwidthBps = 79000;
    return s;
}

void TestLineCarriesLossJitterRttAndConcealment() {
    const std::string line = formatCallStatsLine(makeSample(), nullptr, false);
    CHECK_TRUE(line.find("bwe 79 kbps") != std::string::npos);
    CHECK_TRUE(line.find("tx lost 3 (5.0% last report) rtt 42 ms") != std::string::npos);
    CHECK_TRUE(line.find("rx 1000 pkts lost 12 jitter 18 ms concealed 1.0%") != std::string::npos);
    CHECK_TRUE(line.find("events 7") != std::string::npos);
    CHECK_TRUE(line.find("(final)") == std::string::npos);
}

void TestFinalLineIsMarked() {
    CHECK_TRUE(formatCallStatsLine(makeSample(), nullptr, true).find("Call stats (final):") == 0);
}

void TestIntervalConcealmentUsesThePreviousSample() {
    const CallStatsSample previous = makeSample();
    CallStatsSample current = makeSample();
    current.totalSamples += 100000;
    current.concealedSamples += 10000;
    CHECK_TRUE(concealedPercent(current, &previous) > 9.99 && concealedPercent(current, &previous) < 10.01);
    CHECK_TRUE(formatCallStatsLine(current, &previous, false).find("(interval 10.0%)") != std::string::npos);
}

void TestNoNewSamplesIsReportedAsZeroNotNan() {
    const CallStatsSample current = makeSample();
    CHECK_TRUE(concealedPercent(current, &current) < 0.0);
    CHECK_TRUE(formatCallStatsLine(current, &current, false).find("(interval 0.0%)") != std::string::npos);
}

void TestSendOnlyAndReceiveOnlyLines() {
    CallStatsSample sendOnly = makeSample();
    sendOnly.hasReceive = false;
    CHECK_TRUE(formatCallStatsLine(sendOnly, nullptr, false).find("rx ") == std::string::npos);
    CallStatsSample receiveOnly = makeSample();
    receiveOnly.hasSend = false;
    CHECK_TRUE(formatCallStatsLine(receiveOnly, nullptr, false).find("tx lost") == std::string::npos);
}

void TestSilentConcealmentIsPrintedApartFromTheAudiblePart() {
    CallStatsSample muted = makeSample();
    muted.concealedSamples = 240000;
    muted.silentConcealedSamples = 240000;
    const std::string line = formatCallStatsLine(muted, nullptr, false);
    CHECK_TRUE(line.find("concealed 0.0% (interval 0.0%), silent 50.0%") != std::string::npos);
    CHECK_TRUE(line.find("peer muted") == std::string::npos);

    const CallStatsSample previous = makeSample();
    CallStatsSample mixed = makeSample();
    mixed.totalSamples += 120000;
    mixed.concealedSamples += 36000;
    mixed.silentConcealedSamples += 24000;
    // Whole call: (40800 - 24000) / 600000; interval: (36000 - 24000) / 120000.
    CHECK_TRUE(formatCallStatsLine(mixed, &previous, false).find("concealed 2.8% (interval 10.0%), silent 4.0%") != std::string::npos);
}

void TestSilentLargerThanConcealedDoesNotUnderflow() {
    CallStatsSample current = makeSample();
    current.silentConcealedSamples = current.concealedSamples + 960;
    CHECK_TRUE(concealedPercent(current, nullptr) == 0.0);
    const CallStatsSample previous = makeSample();
    current.totalSamples += 48000;
    CHECK_TRUE(concealedPercent(current, &previous) < 0.0);
}

void TestPeerMutedIsMarked() {
    CallStatsSample sample = makeSample();
    sample.peerMuted = true;
    CHECK_TRUE(formatCallStatsLine(sample, nullptr, false).find(", peer muted") != std::string::npos);
}

void TestRouteNameOfACandidate() {
    CHECK_TRUE(std::string(routeName("relay")) == "turn");
    CHECK_TRUE(std::string(routeName("local")) == "p2p");
    CHECK_TRUE(std::string(routeName("stun")) == "p2p");
    CHECK_TRUE(std::string(routeName("prflx")) == "p2p");
}

} // namespace

int main() {
    TestLineCarriesLossJitterRttAndConcealment();
    TestFinalLineIsMarked();
    TestIntervalConcealmentUsesThePreviousSample();
    TestNoNewSamplesIsReportedAsZeroNotNan();
    TestSendOnlyAndReceiveOnlyLines();
    TestSilentConcealmentIsPrintedApartFromTheAudiblePart();
    TestSilentLargerThanConcealedDoesNotUnderflow();
    TestPeerMutedIsMarked();
    TestRouteNameOfACandidate();
    if (g_failures != 0) {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("call_stats_line: all passed\n");
    return 0;
}
