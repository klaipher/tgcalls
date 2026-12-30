// Reads what the other side sent: libc++'s extensive checks in this file, on every platform that compiles it.
#undef _LIBCPP_HARDENING_MODE
#define _LIBCPP_HARDENING_MODE _LIBCPP_HARDENING_MODE_EXTENSIVE

#include <TgVoipWebrtc/BroadcastMediaC.h>

#include "BroadcastAudioCoreBridge.h"
#include "BroadcastListenerAudio.h"
#include "BroadcastPartHeader.h"
#include "BroadcastSpan.h"
#include "BroadcastVideoDecoder.h"

#include <algorithm>
#include <span>

// Unchecked pointer and length use does not build here (BroadcastSpan.h turns a C pair into a span).
#pragma clang diagnostic error "-Wunsafe-buffer-usage"

namespace {

// The C callers' pointer and length, as one span from here on; a null pointer is an empty one.
std::span<const uint8_t> bytes(const uint8_t *data, size_t size) {
    return broadcast_audio::spanOf(data, size);
}

} // namespace

bool BroadcastPartHeaderParse(const uint8_t *data, size_t size, BroadcastPartHeaderInfo *info) {
    const auto layout = broadcast_media::parsePartHeaderLayout(bytes(data, size));
    if (!layout || !info) {
        return false;
    }
    info->containerOffset = layout->containerOffset;
    info->containerLength = layout->containerLength;
    info->endpointOffset = layout->endpointOffset;
    info->endpointLength = layout->endpointLength;
    info->rotation = layout->rotation;
    info->sliceOffset = layout->sliceOffset;
    info->sliceSize = layout->sliceSize;
    return true;
}

bool BroadcastListenerAudioReadInfo(const uint8_t *data, size_t size, BroadcastListenerAudioInfo *info) {
    if (!info) {
        return false;
    }
    const auto parsed = broadcast_media::readListenerAudioInfo(bytes(data, size));
    if (!parsed) {
        return false;
    }
    *info = BroadcastListenerAudioInfo{};
    info->durationMs = parsed->durationMs;
    const std::span<BroadcastListenerAudioEndpoint> endpoints(info->endpoints);
    for (auto const &it : parsed->videoChannels) {
        if (info->endpointCount == endpoints.size() || it.first.size() >= sizeof(BroadcastListenerAudioEndpoint::endpointId)) {
            return false;
        }
        BroadcastListenerAudioEndpoint &endpoint = endpoints[info->endpointCount];
        const std::span<char> endpointId(endpoint.endpointId);
        std::ranges::copy(it.first, endpointId.begin());
        endpointId[it.first.size()] = 0;
        endpoint.channelId = it.second;
        info->endpointCount++;
    }
    return true;
}

struct BroadcastListenerAudioPart {
    broadcast_media::DecodedListenerAudio audio;
};

BroadcastListenerAudioPartRef BroadcastListenerAudioDecode(const uint8_t *data, size_t size) {
    auto decoded = broadcast_media::decodeListenerAudio(bytes(data, size));
    if (!decoded) {
        return nullptr;
    }
    auto part = new BroadcastListenerAudioPart();
    part->audio = std::move(*decoded);
    return part;
}

void BroadcastListenerAudioPartRelease(BroadcastListenerAudioPartRef part) {
    delete part;
}

bool BroadcastListenerAudioPartEnqueue(BroadcastListenerAudioPartRef part, BroadcastAudioCoreRef core, int64_t timestampMs) {
    if (!part || !core) {
        return false;
    }
    const auto shared = BroadcastAudioCoreShared(core);
    return shared && broadcast_media::enqueueListenerAudio(*shared, timestampMs, part->audio);
}

struct BroadcastVideoDecoder {
    std::shared_ptr<broadcast_media::VideoDecoder> decoder;
};

struct BroadcastVideoPart {
    std::unique_ptr<broadcast_media::VideoPart> part;
};

BroadcastVideoDecoderRef BroadcastVideoDecoderCreate(bool allowHardware) {
    auto handle = new BroadcastVideoDecoder();
    handle->decoder = std::make_shared<broadcast_media::VideoDecoder>(allowHardware);
    return handle;
}

void BroadcastVideoDecoderRelease(BroadcastVideoDecoderRef decoder) {
    delete decoder;
}

BroadcastVideoPartRef BroadcastVideoPartOpen(BroadcastVideoDecoderRef decoder, const uint8_t *data, size_t size) {
    if (!decoder) {
        return nullptr;
    }
    auto part = broadcast_media::VideoPart::open(decoder->decoder, bytes(data, size));
    if (!part) {
        return nullptr;
    }
    auto handle = new BroadcastVideoPart();
    handle->part = std::move(part);
    return handle;
}

void BroadcastVideoPartRelease(BroadcastVideoPartRef part) {
    delete part;
}

bool BroadcastVideoPartFrameAt(BroadcastVideoPartRef part, double seconds, BroadcastVideoFrame *frame) {
    if (!part || !frame) {
        return false;
    }
    broadcast_media::VideoFrame const *decoded = part->part->frameAt(seconds);
    if (!decoded) {
        return false;
    }
    *frame = BroadcastVideoFrame{};
    frame->index = decoded->index;
    frame->pts = decoded->pts;
    frame->rotation = decoded->rotation;
    frame->width = decoded->width;
    frame->height = decoded->height;
    frame->pixelBuffer = decoded->pixelBuffer;
    if (!decoded->pixelBuffer) {
        frame->y = decoded->y.data();
        frame->u = decoded->u.data();
        frame->v = decoded->v.data();
        frame->strideY = decoded->strideY;
        frame->strideU = decoded->strideU;
        frame->strideV = decoded->strideV;
    }
    return true;
}
