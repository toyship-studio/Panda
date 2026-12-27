#include "Mcp/Picture.hpp"

#include <miniz.h>

#include <algorithm>

namespace Panda::McpTools {

Picture packPicture(const uint8_t *rgba, uint64_t width, uint64_t height, bool bottomUp, uint64_t maxWidth) {
    Picture picture;
    picture.width = std::min<uint64_t>(width, maxWidth);
    picture.height = std::max<uint64_t>(1, (height * picture.width + width / 2) / width);
    std::vector<uint8_t> rgb(picture.width * picture.height * 3);
    for (uint64_t y = 0; y < picture.height; ++y) {
        const uint64_t y0 = y * height / picture.height;
        const uint64_t y1 = std::max(y0 + 1, (y + 1) * height / picture.height);
        for (uint64_t x = 0; x < picture.width; ++x) {
            const uint64_t x0 = x * width / picture.width;
            const uint64_t x1 = std::max(x0 + 1, (x + 1) * width / picture.width);
            uint64_t sum[3] = {0, 0, 0};
            for (uint64_t sy = y0; sy < y1; ++sy) {
                const uint8_t *row = rgba + (bottomUp ? height - 1 - sy : sy) * width * 4;
                for (uint64_t sx = x0; sx < x1; ++sx) {
                    sum[0] += row[sx * 4];
                    sum[1] += row[sx * 4 + 1];
                    sum[2] += row[sx * 4 + 2];
                }
            }
            const uint64_t count = (y1 - y0) * (x1 - x0);
            uint8_t *out = rgb.data() + (y * picture.width + x) * 3;
            out[0] = static_cast<uint8_t>((sum[0] + count / 2) / count);
            out[1] = static_cast<uint8_t>((sum[1] + count / 2) / count);
            out[2] = static_cast<uint8_t>((sum[2] + count / 2) / count);
        }
    }

    size_t size = 0;
    void *png = tdefl_write_image_to_png_file_in_memory_ex(
        rgb.data(), static_cast<int>(picture.width), static_cast<int>(picture.height), 3, &size, 6, MZ_FALSE
    );
    if (png == nullptr) { return picture; }
    picture.png.assign(static_cast<const uint8_t *>(png), static_cast<const uint8_t *>(png) + size);
    mz_free(png);
    return picture;
}

} // namespace Panda::McpTools
