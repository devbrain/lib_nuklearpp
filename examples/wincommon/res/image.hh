#pragma once

/**
 * @file image.hh
 * @brief Decoded pictures: icons, bitmaps and cursors, as RGBA pixels ready for a texture
 */

#include <cstdint>
#include <vector>

namespace wincommon::res {
    /// RGBA pixels, 4 bytes each, rows top to bottom; transparent pixels have alpha 0
    struct rgba_image {
        int width{0};
        int height{0};
        std::vector<std::uint8_t> pixels;

        [[nodiscard]] bool empty() const noexcept { return width == 0 || height == 0; }

        /// The pixel at (x, y) as 0xRRGGBBAA
        [[nodiscard]] std::uint32_t at(int x, int y) const {
            const std::uint8_t* p = pixels.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                                                     static_cast<std::size_t>(x)) * 4u;
            return (std::uint32_t{p[0]} << 24) | (std::uint32_t{p[1]} << 16) | (std::uint32_t{p[2]} << 8) | p[3];
        }
    };

    /// A cursor: its picture and the hot spot (the pixel that points)
    struct cursor_image {
        rgba_image image;
        int hot_x{0};
        int hot_y{0};
    };
}
