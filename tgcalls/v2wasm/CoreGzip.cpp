#include "v2wasm/CoreGzip.h"

#include "v2wasm/CallCoreABI.h"

#include <algorithm>

namespace tgcalls {
namespace v2wasm {

bool coreIsGzip(std::vector<uint8_t> const &data) {
    if (data.size() < 2) {
        return false;
    }
    return (data[0] == 0x1f && data[1] == 0x8b) || (data[0] == 0x78 && data[1] == 0x9c);
}

std::optional<std::vector<uint8_t>> coreGzipData(std::vector<uint8_t> const &data) {
    if (data.empty()) {
        return std::nullopt;
    }
    // Deflate worst-case expansion (~0.1% + constants) + gzip container.
    const size_t outCap = data.size() + data.size() / 1000 + 128;
    std::vector<uint8_t> output(outCap);
    const int32_t written = tgcalls_host_deflate(data.data(), data.size(), output.data(), outCap);
    if (written < 0) {
        return std::nullopt;
    }
    output.resize((size_t)written);
    return output;
}

std::optional<std::vector<uint8_t>> coreGunzipData(std::vector<uint8_t> const &data, size_t sizeLimit) {
    if (data.empty()) {
        return std::nullopt;
    }
    // outCap doubles as the host-enforced inflate size limit (zip-bomb bound). The buffer starts near the size of a
    // real message and grows up to sizeLimit: a vector of the whole limit is zero-filled byte by byte inside the
    // interpreter for every packet, and the module's linear memory never shrinks again. The host reports "does not
    // fit" and "damaged" alike as -1, so a damaged packet is tried once per size.
    size_t capacity = std::min(sizeLimit, std::max<size_t>(16 * 1024, data.size() * 8));
    while (true) {
        std::vector<uint8_t> output(capacity);
        const int32_t written = tgcalls_host_inflate(data.data(), data.size(), output.data(), capacity);
        if (written >= 0) {
            output.resize((size_t)written);
            output.shrink_to_fit();
            return output;
        }
        if (capacity >= sizeLimit) {
            return std::nullopt;
        }
        capacity = std::min(sizeLimit, capacity * 16);
    }
}

} // namespace v2wasm
} // namespace tgcalls
