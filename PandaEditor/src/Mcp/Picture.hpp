#pragma once

#include <cstdint>
#include <vector>

namespace Panda::McpTools {

constexpr int PICTURE_WIDTH = 1280; // of a picture the call names no width for

struct Picture final {
    std::vector<uint8_t> png; // empty — the picture could not be packed
    uint64_t width = 0;
    uint64_t height = 0;
};

// The picture of an answer: RGBA rows as the graphics API left them (bottomUp — the last row of the
// picture comes first) → a PNG scaled down to maxWidth where it is wider: each of its pixels is the
// average of the ones it covers (a viewport on a 2x display is twice the asked width).
Picture packPicture(const uint8_t *rgba, uint64_t width, uint64_t height, bool bottomUp, uint64_t maxWidth);

} // namespace Panda::McpTools
