#pragma once

#include "Fern/Base/Base.hpp"

#include <atomic>
#include <cstdint>

namespace Fern {

// The size in pixels of the back buffer of a window, as its GL context keeps it for
// GraphicsContext::getDefaultFrameBufferSize: the thread of the window writes it when the buffer
// changes, the thread that draws reads it. The two numbers travel in one word, so a reader never
// gets the width of one size with the height of another.
class FrameBufferSize final {
public:
    void set(int width, int height) {
        const uint64_t packedWidth = width > 0 ? static_cast<uint64_t>(width) : 0;
        const uint64_t packedHeight = height > 0 ? static_cast<uint64_t>(height) : 0;
        m_packed.store((packedWidth << 32) | packedHeight, std::memory_order_relaxed);
    }

    Size get() const {
        const uint64_t packed = m_packed.load(std::memory_order_relaxed);
        return Size(static_cast<float>(packed >> 32), static_cast<float>(packed & 0xffffffffu));
    }

private:
    std::atomic<uint64_t> m_packed{0};
};

} // namespace Fern
