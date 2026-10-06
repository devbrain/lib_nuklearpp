//
// Created by igor on 01/10/2026.
//

#pragma once

#include <concepts>
#include <nuklearpp/nuklear.hh>
#include <nuklearpp/detail/type_utils.hh>

namespace nkx::detail {
    template<typename T>
    concept vector2_members_like = requires(const T& t)
    {
        { t.x } -> std::convertible_to <float>;
        { t.y } -> std::convertible_to <float>;
    };

    template<typename T>
    concept vector2_methods_like = requires(const T& t)
    {
        { t.x() } -> std::convertible_to <float>;
        { t.y() } -> std::convertible_to <float>;
    };

    template<typename T>
    concept vector2_like = vector2_members_like <T> || vector2_methods_like <T>;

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

    template<typename T>
    concept rect_extents_members_like = requires(const T& t) {
        { t.w } -> std::convertible_to <float>;
        { t.h } -> std::convertible_to <float>;
    } || requires(const T& t) {
        { t.width } -> std::convertible_to <float>;
        { t.height } -> std::convertible_to <float>;
    };

    template<typename T>
    concept rect_extents_methods_like = requires(const T& t) {
        { t.w() } -> std::convertible_to <float>;
        { t.h() } -> std::convertible_to <float>;
    } || requires(const T& t) {
        { t.width() } -> std::convertible_to <float>;
        { t.height() } -> std::convertible_to <float>;
    };

    template<typename T>
    concept rect_extents_like = rect_extents_members_like <T> || rect_extents_methods_like <T>;

    template<typename T>
    concept rect_like = vector2_like <T> && rect_extents_like <T>;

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

    // Explicit named aliases
    template<vector2_like T>
    [[nodiscard]] constexpr struct nk_vec2 to_nk_vec2(const T& v) noexcept {
        return to_nk(v);
    }

    template<vector2_like T>
    [[nodiscard]] constexpr struct nk_vec2i to_nk_vec2_i(const T& v) noexcept {
        return to_nk_i(v);
    }

    template<rect_like T>
    [[nodiscard]] constexpr struct nk_rect to_nk_rect(const T& r) noexcept {
        return to_nk(r);
    }

    template<rect_like T>
    [[nodiscard]] constexpr struct nk_recti to_nk_rect_i(const T& r) noexcept {
        return to_nk_i(r);
    }

    // =========================================================================
    // Size / Dimension Concepts & Converters
    // =========================================================================

    /**
     * @brief Concept for pure 2D size/dimension types (width/height or w/h without position x/y)
     */
    template<typename T>
    concept size_like = (!vector2_like<T>) && rect_extents_like<T>;

    /**
     * @brief Concept for any type representing 2D dimensions: either size_like ({width, height})
     *        or vector2_like ({x, y}, including Nuklear's native struct nk_vec2).
     *        Rects are excluded: they are vector2_like by position, but to_nk(rect) yields nk_rect.
     */
    template<typename T>
    concept dimension2_like = size_like<T> || (vector2_like<T> && !rect_like<T>);

    /**
     * @brief Convert any pure size-like type to Nuklear's float struct nk_vec2 (width -> x, height -> y)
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
     * @brief Convert any pure size-like type to Nuklear's integer struct nk_vec2i (width -> x, height -> y)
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
     * @brief Convert any 2D dimension (size_like or vector2_like) to float struct nk_vec2
     */
    template<dimension2_like T>
    [[nodiscard]] constexpr struct nk_vec2 to_nk_size(const T& d) noexcept {
        return to_nk(d);
    }

    /**
     * @brief Convert any 2D dimension (size_like or vector2_like) to integer struct nk_vec2i
     */
    template<dimension2_like T>
    [[nodiscard]] constexpr struct nk_vec2i to_nk_size_i(const T& d) noexcept {
        return to_nk_i(d);
    }

    /// A coordinate written in place, converted to float: an integral or floating-point type, or an unscoped enum
    /// (its constants); not bool, not a character type
    template<typename T>
    concept coordinate =
        ((std::integral<T> || std::floating_point<T>) && !std::same_as<T, bool> && !std::same_as<T, char> &&
         !std::same_as<T, wchar_t> && !std::same_as<T, char8_t> && !std::same_as<T, char16_t> &&
         !std::same_as<T, char32_t>) ||
        (std::is_enum_v<T> && std::is_convertible_v<T, int>);

    /**
     * @brief A rectangle parameter: any rect_like value, or `{x, y, w, h}` written in place, of any numbers (a
     * template parameter couldn't be deduced from braces). Used where an API takes one rectangle, e.g. popup bounds.
     */
    struct any_rect {
        struct nk_rect value;

        template<coordinate X, coordinate Y, coordinate W, coordinate H>
        constexpr any_rect(X x, Y y, W w, H h) noexcept // NOLINT(google-explicit-constructor)
            : value{static_cast<float>(+x), static_cast<float>(+y), static_cast<float>(+w), static_cast<float>(+h)} {
        }

        template<rect_like R>
        constexpr any_rect(const R& r) noexcept // NOLINT(google-explicit-constructor)
            : value(to_nk_rect(r)) {
        }
    };

    /**
     * @brief A size parameter: any dimension2_like value ({x, y} or {width, height} types), or `{w, h}` written in
     * place, of any numbers. Used where an API takes one size, e.g. a menu's popup size.
     */
    struct any_size {
        struct nk_vec2 value;

        template<coordinate W, coordinate H>
        constexpr any_size(W w, H h) noexcept // NOLINT(google-explicit-constructor)
            : value{static_cast<float>(+w), static_cast<float>(+h)} {
        }

        template<dimension2_like S>
        constexpr any_size(const S& s) noexcept // NOLINT(google-explicit-constructor)
            : value(to_nk_size(s)) {
        }
    };

    /// A point parameter: any vector2_like value that isn't a rectangle, or `{x, y}` written in place, of any numbers
    struct any_point {
        struct nk_vec2 value;

        template<coordinate X, coordinate Y>
        constexpr any_point(X x, Y y) noexcept // NOLINT(google-explicit-constructor)
            : value{static_cast<float>(+x), static_cast<float>(+y)} {
        }

        template<vector2_like P>
            requires (!rect_like <P>)
        constexpr any_point(const P& p) noexcept // NOLINT(google-explicit-constructor)
            : value(to_nk_vec2(p)) {
        }
    };
}

namespace nkx {
    // The geometry parameters, public (their home stays nkx::detail, as core's signatures name them)
    using detail::any_point;
    using detail::any_rect;
    using detail::any_size;
}
