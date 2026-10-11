#pragma once

/**
 * @file color.hh
 * @brief nkx::color, the library's color value (red, green, blue and alpha bytes), and nkx::hsva.
 *
 * nkx::color is to colors what nkx::point and nkx::rect are to geometry: a small value type that converts from any
 * color type and to Nuklear's. "Any color type" means a type with `r`, `g`, `b` (and optionally `a`) or `red`,
 * `green`, `blue` (and optionally `alpha`) members or accessor functions: nk_color, nk_colorf, an SDL color or a
 * program's own. Integer channels are taken as 0..255 bytes (clamped), floating point channels as 0..1 (scaled and
 * clamped); a type without alpha is opaque.
 *
 * Option fields that hold a color hold an `nkx::optional<nkx::color>`, so they accept braces, any color type, or
 * nothing (the style's color).
 *
 * @code
 * const nkx::color orange{255, 128, 0};
 * const nkx::color same = nkx::color::hex(0xFF8000);
 * const nkx::color glass = orange.with_alpha(128);
 * struct nk_color native = orange;          // converts implicitly
 * @endcode
 */

#include <nuklearpp/detail/color.hh>
#include <nuklearpp/nuklear.hh>

#include <concepts>
#include <cstdint>

namespace nkx {
    /// A color as hue, saturation, value and alpha, each in 0..1.
    struct hsva {
        float h{0}; ///< Hue, 0..1 (one full turn of the color wheel).
        float s{0}; ///< Saturation, 0..1.
        float v{0}; ///< Value (brightness), 0..1.
        float a{1}; ///< Alpha, 0 (transparent) .. 1 (opaque); opaque by default.
    };

    /**
     * @brief An RGBA color of bytes.
     *
     * Build it as `nkx::color{255, 128, 0}`, `nkx::color::hex(0xFF8000)`, or from any color type (nk_color,
     * nk_colorf, a program's own type with r, g, b members). It converts implicitly to nk_color and nk_colorf, and
     * every function of the library that takes a color takes it. The default color is opaque black.
     */
    struct color {
        std::uint8_t r{0};   ///< Red, 0..255.
        std::uint8_t g{0};   ///< Green, 0..255.
        std::uint8_t b{0};   ///< Blue, 0..255.
        std::uint8_t a{255}; ///< Alpha, 0 (transparent) .. 255 (opaque).

        /// Opaque black.
        constexpr color() noexcept = default;

        /**
         * @brief A color from its channels: `{r, g, b}` or `{r, g, b, a}`.
         * @param red Red, 0..255.
         * @param green Green, 0..255.
         * @param blue Blue, 0..255.
         * @param alpha Alpha, 0..255; opaque (255) by default.
         */
        constexpr color(std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t alpha = 255) noexcept
            : r(red),
              g(green),
              b(blue),
              a(alpha) {
        }

        /**
         * @brief Converts any color type (nk_color, nk_colorf, a program's own) implicitly.
         *
         * Integer channels are clamped to 0..255; floating point channels are scaled from 0..1 to bytes, rounded
         * and clamped. A type without an alpha channel gives an opaque color.
         * @tparam C The color type.
         * @param c The color to convert.
         */
        template<detail::color_like C>
            requires (!std::same_as<C, color>)
        constexpr color(const C& c) noexcept // NOLINT(google-explicit-constructor)
            : color(from_nk(detail::to_nk_color(c))) {
        }

        /**
         * @brief An opaque color from red, green and blue bytes.
         * @param red Red, 0..255.
         * @param green Green, 0..255.
         * @param blue Blue, 0..255.
         * @return The color, with alpha 255.
         */
        [[nodiscard]] static constexpr color rgb(std::uint8_t red, std::uint8_t green, std::uint8_t blue) noexcept {
            return {red, green, blue};
        }
        /**
         * @brief A color from red, green, blue and alpha bytes.
         * @param red Red, 0..255.
         * @param green Green, 0..255.
         * @param blue Blue, 0..255.
         * @param alpha Alpha, 0 (transparent) .. 255 (opaque).
         * @return The color.
         */
        [[nodiscard]] static constexpr color rgba(std::uint8_t red, std::uint8_t green, std::uint8_t blue,
                                                  std::uint8_t alpha) noexcept {
            return {red, green, blue, alpha};
        }
        /**
         * @brief An opaque color from a 0xRRGGBB number, as written in HTML and CSS.
         * @param rrggbb Red in bits 16..23, green in bits 8..15, blue in bits 0..7; higher bits are ignored.
         * @return The color, with alpha 255.
         */
        [[nodiscard]] static constexpr color hex(std::uint32_t rrggbb) noexcept {
            return {static_cast<std::uint8_t>((rrggbb >> 16) & 0xFF), static_cast<std::uint8_t>((rrggbb >> 8) & 0xFF),
                    static_cast<std::uint8_t>(rrggbb & 0xFF)};
        }
        /**
         * @brief A color from hue, saturation, value and alpha (Nuklear's conversion).
         * @param c The color, each channel 0..1.
         * @return The color, rounded to bytes.
         * @see to_hsva
         */
        [[nodiscard]] static color from_hsva(hsva c) noexcept {
            return from_nk(nk_hsva_f(c.h, c.s, c.v, c.a));
        }

        /**
         * @brief This color with another alpha.
         * @param alpha The new alpha, 0 (transparent) .. 255 (opaque).
         * @return The same red, green and blue with `alpha`.
         */
        [[nodiscard]] constexpr color with_alpha(std::uint8_t alpha) const noexcept { return {r, g, b, alpha}; }
        /**
         * @brief The complement of each of red, green and blue (255 minus the channel), the alpha kept.
         *
         * Used, for example, for an inverting focus rectangle in the Windows style.
         * @return The inverted color.
         */
        [[nodiscard]] constexpr color inverted() const noexcept {
            return {static_cast<std::uint8_t>(255 - r), static_cast<std::uint8_t>(255 - g),
                    static_cast<std::uint8_t>(255 - b), a};
        }
        /**
         * @brief This color as hue, saturation, value and alpha, each 0..1 (Nuklear's conversion).
         * @return The HSVA form of the color.
         * @see from_hsva
         */
        [[nodiscard]] hsva to_hsva() const noexcept {
            hsva out;
            nk_color_hsva_f(&out.h, &out.s, &out.v, &out.a, *this);
            return out;
        }

        /// Converts to Nuklear's byte color.
        constexpr operator struct nk_color() const noexcept { // NOLINT(google-explicit-constructor)
            return {r, g, b, a};
        }
        /// Converts to Nuklear's float color (each channel 0..1).
        operator struct nk_colorf() const noexcept { // NOLINT(google-explicit-constructor)
            return nk_color_cf(*this);
        }

        /// Two colors are equal when all four channels are.
        friend constexpr bool operator==(const color&, const color&) noexcept = default;

      private:
        [[nodiscard]] static constexpr color from_nk(struct nk_color c) noexcept { return {c.r, c.g, c.b, c.a}; }
    };
}
