#ifndef TGCALLS_CALL_LOG_REDACTION_H
#define TGCALLS_CALL_LOG_REDACTION_H

#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

namespace tgcalls {

namespace call_log_redaction_detail {

inline bool isDigit(char c) {
    return c >= '0' && c <= '9';
}

inline bool isHexDigit(char c) {
    return isDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

inline bool isWordChar(char c) {
    return isDigit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

inline unsigned hexValue(char c) {
    if (isDigit(c)) {
        return (unsigned)(c - '0');
    }
    if (c >= 'a' && c <= 'f') {
        return (unsigned)(c - 'a' + 10);
    }
    return (unsigned)(c - 'A' + 10);
}

// The end of a value in a log line: JSON string end, an escaped "\r\n" (the SDP inside signaling JSON), a line end
// or a space.
inline bool isValueEnd(char c) {
    return c == '"' || c == '\\' || c == '\r' || c == '\n' || c == ' ';
}

inline constexpr const char kRedacted[] = "[redacted]";

// "key": "value" -> "key": "[redacted]" for every occurrence of the quoted key.
inline std::string redactJsonStringValues(std::string const &text, std::string const &key) {
    const std::string quotedKey = "\"" + key + "\"";
    std::string result;
    result.reserve(text.size());
    size_t position = 0;
    while (true) {
        const size_t found = text.find(quotedKey, position);
        if (found == std::string::npos) {
            break;
        }
        size_t i = found + quotedKey.size();
        while (i < text.size() && text[i] == ' ') {
            i++;
        }
        if (i >= text.size() || text[i] != ':') {
            result.append(text, position, i - position);
            position = i;
            continue;
        }
        i++;
        while (i < text.size() && text[i] == ' ') {
            i++;
        }
        if (i >= text.size() || text[i] != '"') {
            result.append(text, position, i - position);
            position = i;
            continue;
        }
        const size_t valueStart = i + 1;
        size_t valueEnd = valueStart;
        while (valueEnd < text.size() && text[valueEnd] != '"') {
            valueEnd += text[valueEnd] == '\\' ? 2 : 1;
        }
        if (valueEnd > text.size()) {
            valueEnd = text.size();
        }
        result.append(text, position, valueStart - position);
        result += kRedacted;
        position = valueEnd;
    }
    result.append(text, position, std::string::npos);
    return result;
}

// "<prefix><value>" -> "<prefix>[redacted]". With skipFirstToken the first space-separated token after the prefix
// stays (the hash algorithm of "a=fingerprint:sha-256 <value>").
inline std::string redactAttributeValues(std::string const &text, std::string const &prefix, bool skipFirstToken) {
    std::string result;
    result.reserve(text.size());
    size_t position = 0;
    while (true) {
        const size_t found = text.find(prefix, position);
        if (found == std::string::npos) {
            break;
        }
        size_t valueStart = found + prefix.size();
        if (skipFirstToken) {
            while (valueStart < text.size() && !isValueEnd(text[valueStart])) {
                valueStart++;
            }
            if (valueStart >= text.size() || text[valueStart] != ' ') {
                result.append(text, position, valueStart - position);
                position = valueStart;
                continue;
            }
            valueStart++;
        }
        size_t valueEnd = valueStart;
        while (valueEnd < text.size() && !isValueEnd(text[valueEnd])) {
            valueEnd++;
        }
        result.append(text, position, valueStart - position);
        if (valueEnd > valueStart) {
            result += kRedacted;
        }
        position = valueEnd;
    }
    result.append(text, position, std::string::npos);
    return result;
}

// Length of a dotted-quad IPv4 address at `start`, or 0. The address must not continue into a word or another
// dotted group ("1.2.3.4.5", a version string, stays as it is).
inline size_t ipv4Length(std::string const &text, size_t start) {
    size_t i = start;
    for (int part = 0; part < 4; part++) {
        if (part > 0) {
            if (i >= text.size() || text[i] != '.') {
                return 0;
            }
            i++;
        }
        const size_t partStart = i;
        unsigned value = 0;
        while (i < text.size() && isDigit(text[i]) && i - partStart < 4) {
            value = value * 10 + (unsigned)(text[i] - '0');
            i++;
        }
        const size_t digits = i - partStart;
        if (digits == 0 || digits > 3 || value > 255) {
            return 0;
        }
    }
    if (i < text.size() && (isWordChar(text[i]) || (text[i] == '.' && i + 1 < text.size() && isDigit(text[i + 1])))) {
        return 0;
    }
    return i - start;
}

// "a.b.c.d" -> "a.b.c.x", as WebRTC's IPAddress::ToSensitiveString.
inline std::string shortenedIpv4(std::string const &address) {
    const size_t lastDot = address.rfind('.');
    return address.substr(0, lastDot) + ".x";
}

// Length of an IPv6 address at `start` and its first three groups, or 0. Eight groups, or fewer with one "::".
// A run of hex and colons that goes on into a word or a dot (a clock time "20:38:36.157", an IPv4-mapped tail)
// is not taken; a MAC address or a fingerprint has the wrong group count.
inline size_t ipv6Length(std::string const &text, size_t start, unsigned firstGroups[3]) {
    size_t end = start;
    while (end < text.size() && (isHexDigit(text[end]) || text[end] == ':')) {
        end++;
    }
    if (end < text.size() && (isWordChar(text[end]) || text[end] == '.')) {
        return 0;
    }
    const std::string run = text.substr(start, end - start);
    size_t colons = 0;
    bool hasHexDigit = false;
    for (char c : run) {
        if (c == ':') {
            colons++;
        } else {
            hasHexDigit = true;
        }
    }
    if (colons < 2 || !hasHexDigit || run.find(":::") != std::string::npos) {
        return 0;
    }
    const size_t compression = run.find("::");
    if (compression != std::string::npos && run.find("::", compression + 1) != std::string::npos) {
        return 0;
    }

    std::vector<unsigned> head;
    std::vector<unsigned> tail;
    auto parseGroups = [](std::string const &part, std::vector<unsigned> &groups) -> bool {
        if (part.empty()) {
            return true;
        }
        size_t groupStart = 0;
        while (true) {
            const size_t colon = part.find(':', groupStart);
            const size_t groupEnd = colon == std::string::npos ? part.size() : colon;
            const size_t length = groupEnd - groupStart;
            if (length == 0 || length > 4) {
                return false;
            }
            unsigned value = 0;
            for (size_t k = groupStart; k < groupEnd; k++) {
                value = value * 16 + hexValue(part[k]);
            }
            groups.push_back(value);
            if (colon == std::string::npos) {
                return true;
            }
            groupStart = colon + 1;
        }
    };
    if (compression == std::string::npos) {
        if (!parseGroups(run, head) || head.size() != 8) {
            return 0;
        }
    } else {
        if (!parseGroups(run.substr(0, compression), head) || !parseGroups(run.substr(compression + 2), tail)) {
            return 0;
        }
        if (head.size() + tail.size() > 7) {
            return 0;
        }
    }
    for (size_t k = 0; k < 3; k++) {
        if (k < head.size()) {
            firstGroups[k] = head[k];
        } else if (k >= 8 - tail.size()) {
            firstGroups[k] = tail[k - (8 - tail.size())];
        } else {
            firstGroups[k] = 0;
        }
    }
    return run.size();
}

// Every IPv4 and IPv6 address shortened the way WebRTC's own logs print them.
inline std::string shortenAddresses(std::string const &text) {
    std::string result;
    result.reserve(text.size());
    size_t i = 0;
    while (i < text.size()) {
        const char previous = i > 0 ? text[i - 1] : ' ';
        if (isDigit(text[i]) && !isWordChar(previous) && previous != '.') {
            const size_t length = ipv4Length(text, i);
            if (length != 0) {
                result += shortenedIpv4(text.substr(i, length));
                i += length;
                continue;
            }
        }
        if ((isHexDigit(text[i]) || text[i] == ':') && !isWordChar(previous) && previous != '.' && previous != ':') {
            unsigned groups[3] = { 0, 0, 0 };
            const size_t length = ipv6Length(text, i, groups);
            if (length != 0) {
                char buffer[64];
                const int written = std::snprintf(buffer, sizeof(buffer), "%x:%x:%x:x:x:x:x:x", groups[0], groups[1], groups[2]);
                if (written > 0) {
                    result += buffer;
                    i += length;
                    continue;
                }
            }
        }
        result += text[i];
        i++;
    }
    return result;
}

} // namespace call_log_redaction_detail

// For call log lines that carry signaling (ICE candidates, the SDP, InitialSetup): IP addresses are shortened as
// WebRTC's own logs print them (a.b.c.x, h:h:h:x:x:x:x:x), the ICE password and the DTLS fingerprint values are
// removed. Candidate type, protocol, port, network id, the ICE ufrag (sent in clear in every connectivity check)
// and the fingerprint hash algorithm and role stay, so connectivity can still be read from a shared log.
// JSON stays JSON: the prefixes the testbench greps ("sendSignalingMessage: {\"@type\": \"offer\"") are unchanged.
inline std::string redactForCallLog(std::string const &text) {
    using namespace call_log_redaction_detail;
    std::string result = redactJsonStringValues(text, "pwd");
    result = redactJsonStringValues(result, "fingerprint");
    result = redactAttributeValues(result, "a=ice-pwd:", false);
    result = redactAttributeValues(result, "a=fingerprint:", true);
    return shortenAddresses(result);
}

} // namespace tgcalls

#endif
