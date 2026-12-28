#ifndef TGCALLS_SCREEN_FRAME_BUFFERS_H
#define TGCALLS_SCREEN_FRAME_BUFFERS_H

#include <CoreFoundation/CoreFoundation.h>
#include <CoreVideo/CoreVideo.h>
#include <IOSurface/IOSurfaceRef.h>

#include <atomic>
#include <cstring>
#include <memory>

#include "CaptureFramePolicy.h"

// The pixel buffers of the direct screen share (planScreenFrame). CoreVideo only, so a host test covers them
// (tests/screen_frame_buffers).

namespace tgcalls {

// One per external capturer, with the switch read when it is made. take() is called on the media thread only; a
// held picture is let go on whatever thread releases it last.
class DirectScreenFrames {
public:
    explicit DirectScreenFrames(bool enabled) : _enabled(enabled), _held(std::make_shared<std::atomic<int>>(0)) {
    }

    ~DirectScreenFrames() {
        if (_pool) {
            CVPixelBufferPoolRelease(_pool);
        }
    }

    DirectScreenFrames(const DirectScreenFrames &) = delete;
    DirectScreenFrames &operator=(const DirectScreenFrames &) = delete;

    // The buffer to send in place of `source`, retained for the caller; null for today's I420 path.
    CVPixelBufferRef take(CVPixelBufferRef source) {
        IOSurfaceRef surface = CVPixelBufferGetIOSurface(source);
        const ScreenFramePlan plan = planScreenFrame(_enabled, CVPixelBufferGetPixelFormatType(source), surface != nullptr, held());
        if (plan == ScreenFramePlan::I420) {
            return nullptr;
        }
        CVPixelBufferRef result = plan == ScreenFramePlan::Direct ? wrap(source, surface) : nullptr;
        return result ? result : copy(source);
    }

    // Captured pictures still held by someone.
    int held() const {
        return _held->load();
    }

private:
    struct Hold {
        CVPixelBufferRef source;
        std::shared_ptr<std::atomic<int>> count;
    };

    static void releaseHold(CFAllocatorRef, const void *value) {
        Hold *hold = static_cast<Hold *>(const_cast<void *>(value));
        CVPixelBufferRelease(hold->source);
        hold->count->fetch_sub(1);
        delete hold;
    }

    // A new pixel buffer over the captured picture's IOSurface, made for this frame. It carries the hold on the
    // captured buffer as an attachment, so the hold ends with the last owner of this buffer, whoever that is:
    // a WebRTC frame, a video sink, or VideoToolbox while the encode is pending. A count kept on a frame wrapper
    // would miss the last two.
    CVPixelBufferRef wrap(CVPixelBufferRef source, IOSurfaceRef surface) {
        CVPixelBufferRef result = nullptr;
        if (CVPixelBufferCreateWithIOSurface(kCFAllocatorDefault, surface, nullptr, &result) != kCVReturnSuccess || !result) {
            return nullptr;
        }
        const CFArrayCallBacks callbacks = { 0, nullptr, releaseHold, nullptr, nullptr };
        Hold *hold = new Hold{CVPixelBufferRetain(source), _held};
        _held->fetch_add(1);
        const void *values[] = { hold };
        CFArrayRef attachment = CFArrayCreate(kCFAllocatorDefault, values, 1, &callbacks);
        if (!attachment) {
            releaseHold(nullptr, hold);
            CVPixelBufferRelease(result);
            return nullptr;
        }
        CVBufferPropagateAttachments(source, result);
        CVBufferSetAttachment(result, CFSTR("TGCallsHeldScreenFrame"), attachment, kCVAttachmentMode_ShouldNotPropagate);
        CFRelease(attachment);
        return result;
    }

    CVPixelBufferRef copy(CVPixelBufferRef source) {
        const size_t width = CVPixelBufferGetWidth(source);
        const size_t height = CVPixelBufferGetHeight(source);
        const OSType format = CVPixelBufferGetPixelFormatType(source);
        if (!_pool || _width != width || _height != height) {
            if (_pool) {
                CVPixelBufferPoolRelease(_pool);
                _pool = nullptr;
            }
            const int32_t formatValue = (int32_t)format;
            const int32_t widthValue = (int32_t)width;
            const int32_t heightValue = (int32_t)height;
            CFNumberRef numbers[] = {
                CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &formatValue),
                CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &widthValue),
                CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &heightValue)
            };
            CFDictionaryRef surface = CFDictionaryCreate(kCFAllocatorDefault, nullptr, nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            const void *keys[] = { kCVPixelBufferPixelFormatTypeKey, kCVPixelBufferWidthKey, kCVPixelBufferHeightKey, kCVPixelBufferIOSurfacePropertiesKey };
            const void *values[] = { numbers[0], numbers[1], numbers[2], surface };
            CFDictionaryRef attributes = CFDictionaryCreate(kCFAllocatorDefault, keys, values, 4, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            if (CVPixelBufferPoolCreate(kCFAllocatorDefault, nullptr, attributes, &_pool) != kCVReturnSuccess) {
                _pool = nullptr;
            }
            CFRelease(attributes);
            CFRelease(surface);
            for (CFNumberRef number : numbers) {
                CFRelease(number);
            }
            _width = width;
            _height = height;
        }
        CVPixelBufferRef result = nullptr;
        if (!_pool || CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault, _pool, &result) != kCVReturnSuccess || !result) {
            return nullptr;
        }
        if (CVPixelBufferLockBaseAddress(source, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess) {
            CVPixelBufferRelease(result);
            return nullptr;
        }
        const bool locked = CVPixelBufferLockBaseAddress(result, 0) == kCVReturnSuccess;
        bool copied = locked;
        for (size_t plane = 0; copied && plane < 2; plane++) {
            const uint8_t *from = static_cast<const uint8_t *>(CVPixelBufferGetBaseAddressOfPlane(source, plane));
            uint8_t *to = static_cast<uint8_t *>(CVPixelBufferGetBaseAddressOfPlane(result, plane));
            if (!from || !to) {
                copied = false;
                break;
            }
            const size_t fromStride = CVPixelBufferGetBytesPerRowOfPlane(source, plane);
            const size_t toStride = CVPixelBufferGetBytesPerRowOfPlane(result, plane);
            const size_t rowSize = CVPixelBufferGetWidthOfPlane(source, plane) * (plane == 0 ? 1 : 2);
            for (size_t row = 0; row < CVPixelBufferGetHeightOfPlane(source, plane); row++) {
                memcpy(to + row * toStride, from + row * fromStride, rowSize);
            }
        }
        if (locked) {
            CVPixelBufferUnlockBaseAddress(result, 0);
        }
        CVPixelBufferUnlockBaseAddress(source, kCVPixelBufferLock_ReadOnly);
        if (!copied) {
            CVPixelBufferRelease(result);
            return nullptr;
        }
        CVBufferPropagateAttachments(source, result);
        return result;
    }

    const bool _enabled;
    std::shared_ptr<std::atomic<int>> _held;
    CVPixelBufferPoolRef _pool = nullptr;
    size_t _width = 0;
    size_t _height = 0;
};

} // namespace tgcalls

#endif
