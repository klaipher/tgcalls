#include "CallLogRedaction.h"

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

using namespace tgcalls;

bool contains(std::string const &text, std::string const &part) {
    return text.find(part) != std::string::npos;
}

// InstanceV2Impl's InitialSetup, as json11 serializes it.
void TestInitialSetupDropsPasswordAndFingerprint() {
    const std::string line = "{\"@type\": \"InitialSetup\", \"fingerprints\": [{\"fingerprint\": "
        "\"14:CA:83:0B:5E:21:9F:44:A0:11:22:33:44:55:66:77:88:99:AA:BB:CC:DD:EE:FF:00:11:22:33:44:55:66:77\", "
        "\"hash\": \"sha-256\", \"setup\": \"actpass\"}], \"pwd\": \"qTuGrsHOmYEdjJ41LYflm9fz\", "
        "\"renomination\": true, \"ufrag\": \"xkJq\"}";
    const std::string redacted = redactForCallLog(line);
    CHECK_TRUE(!contains(redacted, "qTuGrsHOmYEdjJ41LYflm9fz"));
    CHECK_TRUE(!contains(redacted, "14:CA:83"));
    CHECK_TRUE(contains(redacted, "\"pwd\": \"[redacted]\""));
    CHECK_TRUE(contains(redacted, "\"fingerprint\": \"[redacted]\""));
    // What triage needs stays: the hash algorithm, the DTLS role, the ufrag (sent in clear in every STUN check).
    CHECK_TRUE(contains(redacted, "\"hash\": \"sha-256\""));
    CHECK_TRUE(contains(redacted, "\"setup\": \"actpass\""));
    CHECK_TRUE(contains(redacted, "\"ufrag\": \"xkJq\""));
    CHECK_TRUE(redacted.rfind("{\"@type\": \"InitialSetup\"", 0) == 0);
}

// InstanceV2Impl's Candidates: host (private and public), srflx with its related address, relay, IPv6 host.
void TestCandidatesKeepTypeProtocolAndPortButShortenAddresses() {
    const std::string line = "{\"@type\": \"Candidates\", \"candidates\": ["
        "{\"sdpString\": \"candidate:1 1 udp 2122260223 192.168.0.194 50414 typ host generation 0 ufrag xkJq network-id 1\"}, "
        "{\"sdpString\": \"candidate:2 1 udp 1686052607 203.0.113.77 61022 typ srflx raddr 192.168.0.194 rport 50414 "
        "generation 0 ufrag xkJq network-id 1 network-cost 10\"}, "
        "{\"sdpString\": \"candidate:3 1 udp 41885439 198.51.100.23 598 typ relay raddr 0.0.0.0 rport 0\"}, "
        "{\"sdpString\": \"candidate:4 1 udp 2122197247 2001:db8:85a3:12:8a2e:370:7334:1 50415 typ host network-id 2\"}, "
        "{\"sdpString\": \"candidate:5 1 tcp 1518280447 fd74:6572:1::2 9 typ host tcptype active\"}]}";
    const std::string redacted = redactForCallLog(line);
    CHECK_TRUE(!contains(redacted, "192.168.0.194"));
    CHECK_TRUE(!contains(redacted, "203.0.113.77"));
    CHECK_TRUE(!contains(redacted, "198.51.100.23"));
    CHECK_TRUE(!contains(redacted, "8a2e:370:7334"));
    CHECK_TRUE(!contains(redacted, "fd74:6572:1::2"));
    CHECK_TRUE(contains(redacted, "udp 2122260223 192.168.0.x 50414 typ host"));
    CHECK_TRUE(contains(redacted, "203.0.113.x 61022 typ srflx raddr 192.168.0.x rport 50414"));
    CHECK_TRUE(contains(redacted, "198.51.100.x 598 typ relay raddr 0.0.0.x rport 0"));
    CHECK_TRUE(contains(redacted, "2001:db8:85a3:x:x:x:x:x 50415 typ host network-id 2"));
    CHECK_TRUE(contains(redacted, "tcp 1518280447 fd74:6572:1:x:x:x:x:x 9 typ host tcptype active"));
    CHECK_TRUE(contains(redacted, "network-cost 10"));
    CHECK_TRUE(contains(redacted, "ufrag xkJq"));
}

// InstanceV2ReferenceImpl / the wasm core: an offer whose SDP lines are JSON-escaped.
void TestOfferSdpDropsPasswordFingerprintAndAddresses() {
    const std::string line = "{\"@type\": \"offer\", \"sdp\": \"v=0\\r\\no=- 4611731400430051336 2 IN IP4 127.0.0.1\\r\\n"
        "c=IN IP4 203.0.113.9\\r\\na=ice-ufrag:Ab3d\\r\\na=ice-pwd:qTuGrsHOmYEdjJ41LYflm9fz\\r\\n"
        "a=fingerprint:sha-256 14:CA:83:0B:5E:21:9F:44:A0:11:22:33:44:55:66:77:88:99:AA:BB:CC:DD:EE:FF:00:11:22:33:44:55:66:77\\r\\n"
        "a=setup:actpass\\r\\na=candidate:9 1 udp 2122260223 10.10.89.255 50414 typ host\\r\\n"
        "a=rtpmap:111 opus/48000/2\\r\\na=sendrecv\\r\\n\"}";
    const std::string redacted = redactForCallLog(line);
    CHECK_TRUE(!contains(redacted, "qTuGrsHOmYEdjJ41LYflm9fz"));
    CHECK_TRUE(!contains(redacted, "14:CA:83"));
    CHECK_TRUE(!contains(redacted, "203.0.113.9"));
    CHECK_TRUE(!contains(redacted, "10.10.89.255"));
    CHECK_TRUE(contains(redacted, "a=ice-pwd:[redacted]\\r\\n"));
    CHECK_TRUE(contains(redacted, "a=fingerprint:sha-256 [redacted]\\r\\n"));
    CHECK_TRUE(contains(redacted, "a=ice-ufrag:Ab3d\\r\\n"));
    CHECK_TRUE(contains(redacted, "c=IN IP4 203.0.113.x\\r\\n"));
    CHECK_TRUE(contains(redacted, "10.10.89.x 50414 typ host"));
    // The testbench greps these (tools/cli/run-negotiation-tests.sh, tools/parity/p1_diff.py).
    CHECK_TRUE(redacted.rfind("{\"@type\": \"offer\"", 0) == 0);
    CHECK_TRUE(contains(redacted, "a=sendrecv"));
    CHECK_TRUE(contains(redacted, "a=rtpmap:111 opus/48000/2"));
    CHECK_TRUE(contains(redacted, "a=setup:actpass"));
}

void TestIpv6FormsAreShortenedLikeWebRtc() {
    CHECK_TRUE(redactForCallLog("to fe80::1 now") == "to fe80:0:0:x:x:x:x:x now");
    CHECK_TRUE(redactForCallLog("to ::1 now") == "to 0:0:0:x:x:x:x:x now");
    CHECK_TRUE(redactForCallLog("to 2001:67c:4e8:f004::9 now") == "to 2001:67c:4e8:x:x:x:x:x now");
    CHECK_TRUE(redactForCallLog("[2001:DB8:0:0:0:0:0:1]:443") == "[2001:db8:0:x:x:x:x:x]:443");
}

void TestIpv4FormsAreShortened() {
    CHECK_TRUE(redactForCallLog("203.0.113.7:443") == "203.0.113.x:443");
    CHECK_TRUE(redactForCallLog("\"ip\":\"203.0.113.7\"") == "\"ip\":\"203.0.113.x\"");
    const std::string mapped = redactForCallLog("::ffff:203.0.113.7");
    CHECK_TRUE(!contains(mapped, "203.0.113.7"));
    CHECK_TRUE(contains(mapped, "203.0.113.x"));
}

void TestOtherTextIsUntouched() {
    const char *untouched[] = {
        "",
        "2026-11-23 20:38:36.157 negotiated version 9.0.0, screen share mode separate-screencast-channel",
        "build 13.2.0.1234 and 1.2.3.4.5",
        "mac aa:bb:cc:dd:ee:ff",
        "std::string value 12:34",
        "a=rtpmap:111 opus/48000/2 a=extmap:1 urn:ietf:params:rtp-hdrext:ssrc-audio-level",
        "candidate:842163049 1 udp 1677729535",
        "{\"@type\": \"MediaState\", \"isMuted\": false, \"videoState\": \"inactive\"}",
        "\"setup\": \"pwd\"",
    };
    for (const char *text : untouched) {
        CHECK_TRUE(redactForCallLog(text) == text);
    }
}

void TestTruncatedValuesDoNotOverrun() {
    CHECK_TRUE(redactForCallLog("{\"pwd\": \"abcd") == "{\"pwd\": \"[redacted]");
    CHECK_TRUE(redactForCallLog("{\"pwd\": \"ab\\") == "{\"pwd\": \"[redacted]");
    CHECK_TRUE(redactForCallLog("{\"pwd\":") == "{\"pwd\":");
    CHECK_TRUE(redactForCallLog("a=ice-pwd:") == "a=ice-pwd:");
    CHECK_TRUE(redactForCallLog("a=fingerprint:sha-256") == "a=fingerprint:sha-256");
    CHECK_TRUE(redactForCallLog("203.0.113.") == "203.0.113.");
}

} // namespace

int main() {
    TestInitialSetupDropsPasswordAndFingerprint();
    TestCandidatesKeepTypeProtocolAndPortButShortenAddresses();
    TestOfferSdpDropsPasswordFingerprintAndAddresses();
    TestIpv6FormsAreShortenedLikeWebRtc();
    TestIpv4FormsAreShortened();
    TestOtherTextIsUntouched();
    TestTruncatedValuesDoNotOverrun();
    if (g_failures == 0) {
        std::printf("ok\n");
    }
    return g_failures == 0 ? 0 : 1;
}
