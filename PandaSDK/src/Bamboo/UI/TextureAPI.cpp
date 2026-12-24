#include <Bamboo/UI/TextureAPI.hpp>

#include "Bamboo/UI/Platform.hpp"

namespace Bamboo::UI {

PandaUI::TextureHandle createTextureRGBA8(std::span<const uint8_t> pixels, uint16_t width, uint16_t height) {
    if (pixels.size() < static_cast<size_t>(width) * height * 4) { return {}; }
    Platform platform;
    return platform.createTexture(pixels.data(), width, height);
}

void destroyTexture(PandaUI::TextureHandle texture) {
    Platform platform;
    platform.destroyTexture(texture);
}

} // namespace Bamboo::UI
