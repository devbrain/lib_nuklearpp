#pragma once

/**
 * @file common.hh
 * @brief Small helpers the toolkit's sources share (internal): the top-level window being built, a point in a
 * rectangle, a text's width, UTF-8 (docs/design/toolkit.md §20.1)
 */

#include <nuklearpp/nuklear.hh>

#include <cstddef>
#include <string_view>

namespace nkx::ui {
    /// The top-level window of `w` (a Nuklear popup's is its parent's), or null
    [[nodiscard]] inline const struct nk_window* top_level(const struct nk_window* w) noexcept {
        while (w != nullptr && w->parent != nullptr) {
            w = w->parent;
        }
        return w;
    }

    /// The top-level window being built (a group's is its window's, a Nuklear popup's its parent's), or null
    [[nodiscard]] inline const struct nk_window* building_window(const nk_context* ctx) noexcept {
        return top_level(ctx->current);
    }

    /// building_window's name (the toolkit's key for a window), or 0
    [[nodiscard]] inline nk_hash root_window(const nk_context* ctx) noexcept {
        const struct nk_window* w = building_window(ctx);
        return w != nullptr ? w->name : 0;
    }

    /// `p` in `r`, taken half-open: its left and top edges in, its right and bottom out (an empty one holds nothing)
    [[nodiscard]] inline bool inside(const struct nk_rect& r, struct nk_vec2 p) noexcept {
        return p.x >= r.x && p.y >= r.y && p.x < r.x + r.w && p.y < r.y + r.h;
    }

    /// `text`'s width in `font` (0 without a font)
    [[nodiscard]] inline float text_width(const struct nk_user_font* font, std::string_view text) {
        if (font == nullptr || text.empty()) {
            return 0;
        }
        return font->width(font->userdata, font->height, text.data(), static_cast<int>(text.size()));
    }

    /// The length of the UTF-8 sequence `lead` starts
    [[nodiscard]] inline std::size_t utf8_length(char lead) noexcept {
        const auto b = static_cast<unsigned char>(lead);
        return b < 0xC0 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
    }

    /// The code point `s` starts with (0 for an incomplete or invalid sequence)
    [[nodiscard]] inline char32_t decode_utf8(std::string_view s) noexcept {
        if (s.empty()) {
            return 0;
        }
        const auto b = [&](std::size_t i) { return static_cast<char32_t>(static_cast<unsigned char>(s[i])); };
        const char32_t lead = b(0);
        const std::size_t n = lead < 0x80 ? 1 : (lead & 0xE0) == 0xC0 ? 2 : (lead & 0xF0) == 0xE0 ? 3
                            : (lead & 0xF8) == 0xF0 ? 4 : 0;
        if (n == 0 || s.size() < n) {
            return 0;
        }
        char32_t c = n == 1 ? lead : n == 2 ? (lead & 0x1F) : n == 3 ? (lead & 0x0F) : (lead & 0x07);
        for (std::size_t i = 1; i < n; ++i) {
            if ((b(i) & 0xC0) != 0x80) {
                return 0;
            }
            c = (c << 6) | (b(i) & 0x3F);
        }
        return c;
    }
}
