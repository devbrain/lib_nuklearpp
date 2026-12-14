//
// Created by igor on 01/10/2026.
//

#pragma once

/**
 * @file color.hh
 * @brief Conversion of any color type to and from Nuklear's nk_color and nk_colorf.
 *
 * Functions that take a color accept any type whose channels are named r, g, b[, a] or red, green, blue[, alpha],
 * either as data members or as getter methods: Nuklear's own structs, SDL_Color, glm vectors and the like.
 * Floating-point channels are taken as 0.0 to 1.0, integer channels as 0 to 255 (clamped); a type without an alpha
 * channel is opaque. Widgets that edit a color in place need a type whose channels are writable data members.
 */

#include <concepts>
#include <type_traits>
#include <limits>
#include <nuklearpp/nuklear.hh>
#include <nuklearpp/detail/type_utils.hh>

namespace nkx::detail {

    // =========================================================================
    // Color Concepts
    // =========================================================================

    /// Has data members r, g, b and a.
    template<typename T>
    concept color_rgba_members_like = requires(const T& t) {
        { t.r } -> std::convertible_to<float>;
        { t.g } -> std::convertible_to<float>;
        { t.b } -> std::convertible_to<float>;
        { t.a } -> std::convertible_to<float>;
    };

    /// Has data members r, g and b.
    template<typename T>
    concept color_rgb_members_like = requires(const T& t) {
        { t.r } -> std::convertible_to<float>;
        { t.g } -> std::convertible_to<float>;
        { t.b } -> std::convertible_to<float>;
    };

    /// Has data members red, green, blue and alpha.
    template<typename T>
    concept color_full_rgba_members_like = requires(const T& t) {
        { t.red } -> std::convertible_to<float>;
        { t.green } -> std::convertible_to<float>;
        { t.blue } -> std::convertible_to<float>;
        { t.alpha } -> std::convertible_to<float>;
    };

    /// Has data members red, green and blue.
    template<typename T>
    concept color_full_rgb_members_like = requires(const T& t) {
        { t.red } -> std::convertible_to<float>;
        { t.green } -> std::convertible_to<float>;
        { t.blue } -> std::convertible_to<float>;
    };

    /// Has getters r(), g(), b() and a().
    template<typename T>
    concept color_rgba_methods_like = requires(const T& t) {
        { t.r() } -> std::convertible_to<float>;
        { t.g() } -> std::convertible_to<float>;
        { t.b() } -> std::convertible_to<float>;
        { t.a() } -> std::convertible_to<float>;
    };

    /// Has getters r(), g() and b().
    template<typename T>
    concept color_rgb_methods_like = requires(const T& t) {
        { t.r() } -> std::convertible_to<float>;
        { t.g() } -> std::convertible_to<float>;
        { t.b() } -> std::convertible_to<float>;
    };

    /// Has getters red(), green(), blue() and alpha().
    template<typename T>
    concept color_full_rgba_methods_like = requires(const T& t) {
        { t.red() } -> std::convertible_to<float>;
        { t.green() } -> std::convertible_to<float>;
        { t.blue() } -> std::convertible_to<float>;
        { t.alpha() } -> std::convertible_to<float>;
    };

    /// Has getters red(), green() and blue().
    template<typename T>
    concept color_full_rgb_methods_like = requires(const T& t) {
        { t.red() } -> std::convertible_to<float>;
        { t.green() } -> std::convertible_to<float>;
        { t.blue() } -> std::convertible_to<float>;
    };

    /// Has its channels as data members, in either naming.
    template<typename T>
    concept color_members_like = color_rgba_members_like<T> ||
                                color_full_rgba_members_like<T> ||
                                color_rgb_members_like<T> ||
                                color_full_rgb_members_like<T>;

    /// Has its channels as getter methods, in either naming.
    template<typename T>
    concept color_methods_like = color_rgba_methods_like<T> ||
                                color_full_rgba_methods_like<T> ||
                                color_rgb_methods_like<T> ||
                                color_full_rgb_methods_like<T>;

    /// Any type accepted as a color.
    template<typename T>
    concept color_like = color_members_like<T> || color_methods_like<T>;

    // =========================================================================
    // Component Extraction Helpers
    // =========================================================================

    /// True if the color type has an alpha channel.
    template<color_like T>
    inline constexpr bool color_has_alpha_v =
        color_rgba_members_like<T> ||
        color_full_rgba_members_like<T> ||
        color_rgba_methods_like<T> ||
        color_full_rgba_methods_like<T>;

    /// The red channel, whatever its spelling.
    template<color_like T>
    [[nodiscard]] constexpr decltype(auto) get_color_r(const T& c) noexcept {
        if constexpr (color_rgba_members_like<T> || color_rgb_members_like<T>) {
            return c.r;
        } else if constexpr (color_full_rgba_members_like<T> || color_full_rgb_members_like<T>) {
            return c.red;
        } else if constexpr (color_rgba_methods_like<T> || color_rgb_methods_like<T>) {
            return c.r();
        } else {
            return c.red();
        }
    }

    /// The green channel, whatever its spelling.
    template<color_like T>
    [[nodiscard]] constexpr decltype(auto) get_color_g(const T& c) noexcept {
        if constexpr (color_rgba_members_like<T> || color_rgb_members_like<T>) {
            return c.g;
        } else if constexpr (color_full_rgba_members_like<T> || color_full_rgb_members_like<T>) {
            return c.green;
        } else if constexpr (color_rgba_methods_like<T> || color_rgb_methods_like<T>) {
            return c.g();
        } else {
            return c.green();
        }
    }

    /// The blue channel, whatever its spelling.
    template<color_like T>
    [[nodiscard]] constexpr decltype(auto) get_color_b(const T& c) noexcept {
        if constexpr (color_rgba_members_like<T> || color_rgb_members_like<T>) {
            return c.b;
        } else if constexpr (color_full_rgba_members_like<T> || color_full_rgb_members_like<T>) {
            return c.blue;
        } else if constexpr (color_rgba_methods_like<T> || color_rgb_methods_like<T>) {
            return c.b();
        } else {
            return c.blue();
        }
    }

    /// The alpha channel; for a type without one, opaque in the red channel's type (1.0 or 255).
    template<color_like T>
    [[nodiscard]] constexpr auto get_color_a(const T& c) noexcept {
        if constexpr (color_rgba_members_like<T>) {
            return c.a;
        } else if constexpr (color_full_rgba_members_like<T>) {
            return c.alpha;
        } else if constexpr (color_rgba_methods_like<T>) {
            return c.a();
        } else if constexpr (color_full_rgba_methods_like<T>) {
            return c.alpha();
        } else {
            using channel_t = std::remove_cvref_t<decltype(get_color_r(c))>;
            if constexpr (std::is_floating_point_v<channel_t>) {
                return static_cast<channel_t>(1.0);
            } else {
                return static_cast<channel_t>(255);
            }
        }
    }

    /**
     * @brief Converts a single channel to a byte.
     *
     * Floating-point channels are scaled from 0.0..1.0 to 0..255, rounded and clamped (NaN gives 0);
     * integer channels are clamped to 0..255.
     */
    template<typename T>
    [[nodiscard]] constexpr nk_byte color_channel_to_byte(T v) noexcept {
        if constexpr (std::is_floating_point_v<T>) {
            // Clamped before it is scaled: no arithmetic on a NaN, which isn't a constant expression (Clang
            // rejects it)
            if (!(v > T{0})) return 0; // also catches NaN
            if (v >= T{1}) return 255;
            // In (0, 1): scaled to [0.5, 255.5], which truncates to 0..255
            return static_cast<nk_byte>(cast_to<float>(v) * 255.0f + 0.5f);
        } else if constexpr (std::is_same_v<T, nk_byte>) {
            return v;
        } else {
            if constexpr (std::is_signed_v<T>) {
                if (v < 0) return 0;
            }
            if constexpr (std::numeric_limits<T>::max() > 255) {
                if (v > static_cast<T>(255)) return 255;
            }
            return static_cast<nk_byte>(v);
        }
    }

    // =========================================================================
    // Converters: to_nk (nk_color: byte) & to_nk_f (nk_colorf: float)
    // =========================================================================

    /**
     * @brief Converts any color-like type to Nuklear's byte struct nk_color (0..255).
     */
    template<color_like T>
    [[nodiscard]] constexpr struct nk_color to_nk(const T& c) noexcept {
        if constexpr (std::is_same_v<std::remove_cvref_t<T>, struct nk_color>) {
            return c;
        } else {
            struct nk_color res{};
            res.r = color_channel_to_byte(get_color_r(c));
            res.g = color_channel_to_byte(get_color_g(c));
            res.b = color_channel_to_byte(get_color_b(c));
            if constexpr (color_has_alpha_v<T>) {
                res.a = color_channel_to_byte(get_color_a(c));
            } else {
                res.a = 255;
            }
            return res;
        }
    }

    /**
     * @brief Converts any color-like type to Nuklear's float struct nk_colorf (0.0f..1.0f).
     *
     * Floating-point channels are copied without clamping; integer channels are clamped to 0..255 and divided by
     * 255.
     */
    template<color_like T>
    [[nodiscard]] constexpr struct nk_colorf to_nk_f(const T& c) noexcept {
        if constexpr (std::is_same_v<std::remove_cvref_t<T>, struct nk_colorf>) {
            return c;
        } else {
            using channel_t = std::remove_cvref_t<decltype(get_color_r(c))>;
            constexpr bool is_float = std::is_floating_point_v<channel_t>;

            struct nk_colorf res{};
            if constexpr (is_float) {
                res.r = cast_to<float>(get_color_r(c));
                res.g = cast_to<float>(get_color_g(c));
                res.b = cast_to<float>(get_color_b(c));
                if constexpr (color_has_alpha_v<T>) {
                    res.a = cast_to<float>(get_color_a(c));
                } else {
                    res.a = 1.0f;
                }
            } else {
                // Integer channels are clamped to 0..255 first, matching to_nk
                res.r = static_cast<float>(color_channel_to_byte(get_color_r(c))) / 255.0f;
                res.g = static_cast<float>(color_channel_to_byte(get_color_g(c))) / 255.0f;
                res.b = static_cast<float>(color_channel_to_byte(get_color_b(c))) / 255.0f;
                if constexpr (color_has_alpha_v<T>) {
                    res.a = static_cast<float>(color_channel_to_byte(get_color_a(c))) / 255.0f;
                } else {
                    res.a = 1.0f;
                }
            }
            return res;
        }
    }

    // =========================================================================
    // Explicit Named Aliases
    // =========================================================================

    /// Same as to_nk(c) for a color.
    template<color_like T>
    [[nodiscard]] constexpr struct nk_color to_nk_color(const T& c) noexcept {
        return to_nk(c);
    }

    /// Same as to_nk_f(c).
    template<color_like T>
    [[nodiscard]] constexpr struct nk_colorf to_nk_colorf(const T& c) noexcept {
        return to_nk_f(c);
    }

    // =========================================================================
    // Writing back: from nk_colorf into a color type with writable channel members
    // =========================================================================

    /**
     * @brief Color types whose channels are assignable data members (r, g, b[, a] or red, green, blue[, alpha]).
     *
     * A widget can write an edited color back into such a type; types with only getter methods can't be written.
     */
    template<typename T>
    concept writable_color = color_members_like<T> && !std::is_const_v<T> &&
        (requires(T& t) { t.r = t.r; t.g = t.g; t.b = t.b; } ||
         requires(T& t) { t.red = t.red; t.green = t.green; t.blue = t.blue; });

    /// Writes one channel from 0.0..1.0: floating-point channels keep the value, integer channels get 0..255.
    template<typename Channel>
    constexpr void assign_channel(Channel& channel, float value) noexcept {
        if constexpr (std::is_floating_point_v<Channel>) {
            if constexpr (std::is_same_v<Channel, float>) {
                channel = value;
            } else {
                channel = static_cast<Channel>(value);
            }
        } else {
            const nk_byte byte = color_channel_to_byte(value);
            if constexpr (std::is_same_v<Channel, nk_byte>) {
                channel = byte;
            } else {
                channel = static_cast<Channel>(byte);
            }
        }
    }

    /// Writes `f` into `c`; the alpha channel only if `c` has one.
    template<writable_color T>
    constexpr void assign_color(T& c, const struct nk_colorf& f) noexcept {
        if constexpr (color_rgba_members_like<T> || color_rgb_members_like<T>) {
            assign_channel(c.r, f.r);
            assign_channel(c.g, f.g);
            assign_channel(c.b, f.b);
            if constexpr (color_rgba_members_like<T>) {
                assign_channel(c.a, f.a);
            }
        } else {
            assign_channel(c.red, f.r);
            assign_channel(c.green, f.g);
            assign_channel(c.blue, f.b);
            if constexpr (color_full_rgba_members_like<T>) {
                assign_channel(c.alpha, f.a);
            }
        }
    }

} // namespace nkx::detail
