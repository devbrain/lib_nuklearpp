#pragma once

/**
 * @file color.hh
 * @brief A color value, as nkx::point and nkx::rect are geometry's (docs/design/toolkit.md §30.6): r, g, b, a bytes,
 * from any color type and to Nuklear's
 */

#include <nuklearpp/detail/color.hh>
#include <nuklearpp/nuklear.hh>

#include <concepts>
#include <cstdint>

namespace nkx {
    /// A color's hue, saturation, value and alpha, each 0..1
    struct hsva {
        float h{0};
        float s{0};
        float v{0};
        float a{1};
    };

    /**
     * @brief An RGBA color of bytes: `nkx::color{255, 128, 0}`, `nkx::color::hex(0xFF8000)`, or any color type
     * (nk_color, a program's own with r, g, b members). It converts to nk_color and nk_colorf, and every function
     * that takes a color takes it.
     */
    struct color {
        std::uint8_t r{0};
        std::uint8_t g{0};
        std::uint8_t b{0};
        std::uint8_t a{255};

        constexpr color() noexcept = default;

        /// `{r, g, b}` or `{r, g, b, a}`, bytes
        constexpr color(std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t alpha = 255) noexcept
            : r(red),
              g(green),
              b(blue),
              a(alpha) {
        }

        /// Any color type (nk_color, nk_colorf, a program's own)
        template<detail::color_like C>
            requires (!std::same_as<C, color>)
        constexpr color(const C& c) noexcept // NOLINT(google-explicit-constructor)
            : color(from_nk(detail::to_nk_color(c))) {
        }

        [[nodiscard]] static constexpr color rgb(std::uint8_t red, std::uint8_t green, std::uint8_t blue) noexcept {
            return {red, green, blue};
        }
        [[nodiscard]] static constexpr color rgba(std::uint8_t red, std::uint8_t green, std::uint8_t blue,
                                                  std::uint8_t alpha) noexcept {
            return {red, green, blue, alpha};
        }
        /// 0xRRGGBB, opaque
        [[nodiscard]] static constexpr color hex(std::uint32_t rrggbb) noexcept {
            return {static_cast<std::uint8_t>((rrggbb >> 16) & 0xFF), static_cast<std::uint8_t>((rrggbb >> 8) & 0xFF),
                    static_cast<std::uint8_t>(rrggbb & 0xFF)};
        }
        [[nodiscard]] static color from_hsva(hsva c) noexcept {
            return from_nk(nk_hsva_f(c.h, c.s, c.v, c.a));
        }

        [[nodiscard]] constexpr color with_alpha(std::uint8_t alpha) const noexcept { return {r, g, b, alpha}; }
        /// Each channel's complement, the alpha kept (an inverting focus rectangle's)
        [[nodiscard]] constexpr color inverted() const noexcept {
            return {static_cast<std::uint8_t>(255 - r), static_cast<std::uint8_t>(255 - g),
                    static_cast<std::uint8_t>(255 - b), a};
        }
        [[nodiscard]] hsva to_hsva() const noexcept {
            hsva out;
            nk_color_hsva_f(&out.h, &out.s, &out.v, &out.a, *this);
            return out;
        }

        constexpr operator struct nk_color() const noexcept { // NOLINT(google-explicit-constructor)
            return {r, g, b, a};
        }
        operator struct nk_colorf() const noexcept { // NOLINT(google-explicit-constructor)
            return nk_color_cf(*this);
        }

        friend constexpr bool operator==(const color&, const color&) noexcept = default;

      private:
        [[nodiscard]] static constexpr color from_nk(struct nk_color c) noexcept { return {c.r, c.g, c.b, c.a}; }
    };
}
