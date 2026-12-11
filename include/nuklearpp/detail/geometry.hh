//
// Created by igor on 01/10/2026.
//

#pragma once

/**
 * @file detail/geometry.hh
 * @brief Conversion of any point, size and rectangle type to Nuklear's nk_vec2, nk_rect and their integer forms.
 *
 * Functions that take a position, size or rectangle accept any type with the right members or getters: x and y for
 * a point; w and h, or width and height, for a size; both for a rectangle. Nuklear's structs, nkx::point, nkx::size
 * and nkx::rect, SDL_FRect, glm vectors and the like all qualify. Values are converted to float (or to short for the
 * integer forms).
 */

#include <concepts>
#include <nuklearpp/nuklear.hh>
#include <nuklearpp/detail/type_utils.hh>

#include <type_traits>

namespace nkx {
    /**
     * @brief Set to true for a type that has the members of a point, a size or a rectangle but must not be taken as
     * one: a position in a coordinate space other than the UI's (a game world, raw window pixels).
     *
     * Functions taking a point, size or rectangle then refuse the type, and nkx::point, nkx::size and nkx::rect don't
     * convert from it. Specialize it right after the type's definition, or in a header every user of the type with
     * the library includes, so every translation unit sees the same answer:
     * @code
     * template<> inline constexpr bool nkx::disable_geometry<game::world_pos> = true;
     * @endcode
     */
    template<typename T>
    inline constexpr bool disable_geometry = false;
}

namespace nkx::detail {
    /// False for a type opted out with nkx::disable_geometry.
    template<typename T>
    concept geometry_enabled = !nkx::disable_geometry<std::remove_cvref_t<T>>;

    /// Has data members x and y.
    template<typename T>
    concept vector2_members_like = geometry_enabled<T> && requires(const T& t)
    {
        { t.x } -> std::convertible_to <float>;
        { t.y } -> std::convertible_to <float>;
    };

    /// Has getters x() and y().
    template<typename T>
    concept vector2_methods_like = geometry_enabled<T> && requires(const T& t)
    {
        { t.x() } -> std::convertible_to <float>;
        { t.y() } -> std::convertible_to <float>;
    };

    /// Any type accepted as a point or vector.
    template<typename T>
    concept vector2_like = vector2_members_like <T> || vector2_methods_like <T>;

    /// Converts a point to nk_vec2.
    template<vector2_like T>
    [[nodiscard]] constexpr struct nk_vec2 to_nk(const T& v) noexcept {
        if constexpr (std::is_same_v <std::remove_cvref_t <T>, struct nk_vec2>) {
            return v;
        } else {
            struct nk_vec2 res{};
            if constexpr (vector2_members_like <T>) {
                res.x = cast_to <float>(v.x);
                res.y = cast_to <float>(v.y);
            } else {
                res.x = cast_to <float>(v.x());
                res.y = cast_to <float>(v.y());
            }
            return res;
        }
    }

    /// Converts a point to nk_vec2i (coordinates cast to short).
    template<vector2_like T>
    [[nodiscard]] constexpr struct nk_vec2i to_nk_i(const T& v) noexcept {
        if constexpr (std::is_same_v <std::remove_cvref_t <T>, struct nk_vec2i>) {
            return v;
        } else {
            struct nk_vec2i res{};
            if constexpr (vector2_members_like <T>) {
                res.x = cast_to <short>(v.x);
                res.y = cast_to <short>(v.y);
            } else {
                res.x = cast_to <short>(v.x());
                res.y = cast_to <short>(v.y());
            }
            return res;
        }
    }

    // =========================================================================
    // Rectangle Concepts & Converters
    // =========================================================================

    /// Has data members w and h, or width and height.
    template<typename T>
    concept rect_extents_members_like = geometry_enabled<T> && (requires(const T& t) {
        { t.w } -> std::convertible_to <float>;
        { t.h } -> std::convertible_to <float>;
    } || requires(const T& t) {
        { t.width } -> std::convertible_to <float>;
        { t.height } -> std::convertible_to <float>;
    });

    /// Has getters w() and h(), or width() and height().
    template<typename T>
    concept rect_extents_methods_like = geometry_enabled<T> && (requires(const T& t) {
        { t.w() } -> std::convertible_to <float>;
        { t.h() } -> std::convertible_to <float>;
    } || requires(const T& t) {
        { t.width() } -> std::convertible_to <float>;
        { t.height() } -> std::convertible_to <float>;
    });

    /// Has a width and a height, in any spelling.
    template<typename T>
    concept rect_extents_like = rect_extents_members_like <T> || rect_extents_methods_like <T>;

    /// Any type accepted as a rectangle: a position and a size.
    template<typename T>
    concept rect_like = vector2_like <T> && rect_extents_like <T>;

    /// Converts a rectangle to nk_rect.
    template<rect_like T>
    [[nodiscard]] constexpr struct nk_rect to_nk(const T& r) noexcept {
        if constexpr (std::is_same_v <std::remove_cvref_t <T>, struct nk_rect>) {
            return r;
        } else {
            struct nk_rect res{};
            if constexpr (vector2_members_like <T>) {
                res.x = cast_to <float>(r.x);
                res.y = cast_to <float>(r.y);
            } else {
                res.x = cast_to <float>(r.x());
                res.y = cast_to <float>(r.y());
            }

            if constexpr (requires(const T& t) { { t.w } -> std::convertible_to <float>; }) {
                res.w = cast_to <float>(r.w);
                res.h = cast_to <float>(r.h);
            } else if constexpr (requires(const T& t) { { t.width } -> std::convertible_to <float>; }) {
                res.w = cast_to <float>(r.width);
                res.h = cast_to <float>(r.height);
            } else if constexpr (requires(const T& t) { { t.w() } -> std::convertible_to <float>; }) {
                res.w = cast_to <float>(r.w());
                res.h = cast_to <float>(r.h());
            } else {
                res.w = cast_to <float>(r.width());
                res.h = cast_to <float>(r.height());
            }
            return res;
        }
    }

    /// Converts a rectangle to nk_recti (values cast to short).
    template<rect_like T>
    [[nodiscard]] constexpr struct nk_recti to_nk_i(const T& r) noexcept {
        if constexpr (std::is_same_v <std::remove_cvref_t <T>, struct nk_recti>) {
            return r;
        } else {
            struct nk_recti res{};
            if constexpr (vector2_members_like <T>) {
                res.x = cast_to <short>(r.x);
                res.y = cast_to <short>(r.y);
            } else {
                res.x = cast_to <short>(r.x());
                res.y = cast_to <short>(r.y());
            }

            if constexpr (requires(const T& t) { { t.w } -> std::convertible_to <float>; }) {
                res.w = cast_to <short>(r.w);
                res.h = cast_to <short>(r.h);
            } else if constexpr (requires(const T& t) { { t.width } -> std::convertible_to <float>; }) {
                res.w = cast_to <short>(r.width);
                res.h = cast_to <short>(r.height);
            } else if constexpr (requires(const T& t) { { t.w() } -> std::convertible_to <float>; }) {
                res.w = cast_to <short>(r.w());
                res.h = cast_to <short>(r.h());
            } else {
                res.w = cast_to <short>(r.width());
                res.h = cast_to <short>(r.height());
            }
            return res;
        }
    }

    /// Same as to_nk(v) for a point.
    template<vector2_like T>
    [[nodiscard]] constexpr struct nk_vec2 to_nk_vec2(const T& v) noexcept {
        return to_nk(v);
    }

    /// Same as to_nk(r) for a rectangle.
    template<rect_like T>
    [[nodiscard]] constexpr struct nk_rect to_nk_rect(const T& r) noexcept {
        return to_nk(r);
    }

    // =========================================================================
    // Size / Dimension Concepts & Converters
    // =========================================================================

    /**
     * @brief Pure 2D size types: width/height or w/h, without a position x/y.
     */
    template<typename T>
    concept size_like = (!vector2_like<T>) && rect_extents_like<T>;

    /**
     * @brief Any type representing 2D dimensions: either size_like ({width, height}) or vector2_like ({x, y},
     * including Nuklear's native struct nk_vec2).
     *
     * Rectangles are excluded: they are vector2_like by position, but to_nk(rect) yields nk_rect.
     */
    template<typename T>
    concept dimension2_like = size_like<T> || (vector2_like<T> && !rect_like<T>);

    /**
     * @brief Converts any pure size-like type to Nuklear's float struct nk_vec2 (width -> x, height -> y).
     */
    template<size_like T>
    [[nodiscard]] constexpr struct nk_vec2 to_nk(const T& s) noexcept {
        struct nk_vec2 res{};
        if constexpr (requires(const T& t) { { t.w } -> std::convertible_to<float>; }) {
            res.x = cast_to<float>(s.w);
            res.y = cast_to<float>(s.h);
        } else if constexpr (requires(const T& t) { { t.width } -> std::convertible_to<float>; }) {
            res.x = cast_to<float>(s.width);
            res.y = cast_to<float>(s.height);
        } else if constexpr (requires(const T& t) { { t.w() } -> std::convertible_to<float>; }) {
            res.x = cast_to<float>(s.w());
            res.y = cast_to<float>(s.h());
        } else {
            res.x = cast_to<float>(s.width());
            res.y = cast_to<float>(s.height());
        }
        return res;
    }

    /**
     * @brief Converts any pure size-like type to Nuklear's integer struct nk_vec2i (width -> x, height -> y).
     */
    template<size_like T>
    [[nodiscard]] constexpr struct nk_vec2i to_nk_i(const T& s) noexcept {
        struct nk_vec2i res{};
        if constexpr (requires(const T& t) { { t.w } -> std::convertible_to<float>; }) {
            res.x = cast_to<short>(s.w);
            res.y = cast_to<short>(s.h);
        } else if constexpr (requires(const T& t) { { t.width } -> std::convertible_to<float>; }) {
            res.x = cast_to<short>(s.width);
            res.y = cast_to<short>(s.height);
        } else if constexpr (requires(const T& t) { { t.w() } -> std::convertible_to<float>; }) {
            res.x = cast_to<short>(s.w());
            res.y = cast_to<short>(s.h());
        } else {
            res.x = cast_to<short>(s.width());
            res.y = cast_to<short>(s.height());
        }
        return res;
    }

    /**
     * @brief Converts any 2D dimension (size_like or vector2_like) to float struct nk_vec2.
     */
    template<dimension2_like T>
    [[nodiscard]] constexpr struct nk_vec2 to_nk_size(const T& d) noexcept {
        return to_nk(d);
    }

    /// A coordinate written in place, converted to float: an integral or floating-point type, or an unscoped enum
    /// (its constants); not bool, not a character type.
    template<typename T>
    concept coordinate =
        ((std::integral<T> || std::floating_point<T>) && !std::same_as<T, bool> && !std::same_as<T, char> &&
         !std::same_as<T, wchar_t> && !std::same_as<T, char8_t> && !std::same_as<T, char16_t> &&
         !std::same_as<T, char32_t>) ||
        (std::is_enum_v<T> && std::is_convertible_v<T, int>);
}
