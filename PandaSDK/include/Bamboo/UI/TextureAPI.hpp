#pragma once

#include <PandaUI/PandaUI.hpp>

#include <cstdint>
#include <span>

namespace Bamboo::UI {

// A picture of the UI made from its pixels: width*height*4 bytes, rows from the top. Fewer
// bytes give no texture.
PandaUI::TextureHandle createTextureRGBA8(std::span<const uint8_t> pixels, uint16_t width, uint16_t height);
void destroyTexture(PandaUI::TextureHandle texture);

} // namespace Bamboo::UI
