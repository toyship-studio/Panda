#pragma once

#include "Bamboo/Base.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace Bamboo::TextureAPI {

struct TexturePixelsRGBA8 {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<unsigned char> pixels;

    explicit operator bool() const {
        return width != 0 && height != 0 && !pixels.empty();
    }
};

TexturePixelsRGBA8 readPixelsRGBA8(TextureHandle handle);

// Full-pixel upload into a runtime texture (AssetManagerAPI::createTextureRGBA8): width*height*4
// bytes. Another count is refused.
void updateRGBA8(TextureHandle handle, std::span<const uint8_t> pixels);

} // namespace Bamboo::TextureAPI
