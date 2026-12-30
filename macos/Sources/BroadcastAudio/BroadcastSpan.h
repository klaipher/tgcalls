#ifndef BROADCAST_SPAN_H
#define BROADCAST_SPAN_H

#include <cstddef>
#include <span>

#pragma clang diagnostic push
#pragma clang diagnostic error "-Wunsafe-buffer-usage"

namespace broadcast_audio {

#pragma clang unsafe_buffer_usage begin
// A pointer and length from a C caller or a C library, as one checked span; a null pointer is an empty one.
template <class T>
std::span<T> spanOf(T *data, size_t size) {
    return data ? std::span<T>(data, size) : std::span<T>();
}
#pragma clang unsafe_buffer_usage end

} // namespace broadcast_audio

#pragma clang diagnostic pop

#endif
