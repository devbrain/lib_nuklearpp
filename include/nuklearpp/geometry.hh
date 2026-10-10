#pragma once

/**
 * @file geometry.hh
 * @brief The geometry value types: nkx::rect, nkx::point and nkx::size (docs/design/toolkit.md §22.4)
 *
 * Floats, as Nuklear's, built implicitly from braces of any numbers (`{10, 20, 100, 30}`) and from any type of the
 * matching concept (an integer rectangle of your own, SDL's, Nuklear's), and converting implicitly to Nuklear's
 * nk_rect and nk_vec2. Parameters, option fields, results and painter views hold them, so a program's own types go
 * anywhere without conversions.
 */

#include <failsafe/enforce.hh>
#include <nuklearpp/detail/flags.hh>
#include <nuklearpp/detail/geometry.hh>

#include <algorithm>
#include <concepts>
#include <optional>
#include <utility>

namespace nkx {
    struct point;
    struct size;
    struct rect;

    /// A point: `x`, `y`
    /**
     * @brief Alignment: text in a widget's cell, a rectangle in another (rect::aligned): at most one horizontal and one vertical value.
     *
     * A missing axis defaults to left and middle, so `align::right` is right and vertically centered
     * (Nuklear's own default for a missing vertical value is top).
     */
    enum class align : nk_flags {
        left   = NK_TEXT_ALIGN_LEFT,
        center = NK_TEXT_ALIGN_CENTERED,
        right  = NK_TEXT_ALIGN_RIGHT,
        top    = NK_TEXT_ALIGN_TOP,
        middle = NK_TEXT_ALIGN_MIDDLE,
        bottom = NK_TEXT_ALIGN_BOTTOM
    };

    NKX_DECLARE_FLAGS(align);

    struct point {
        float x{0};
        float y{0};

        constexpr point() noexcept = default;

        /// `{x, y}` written in place, of any numbers
        template<detail::coordinate X, detail::coordinate Y>
        constexpr point(X px, Y py) noexcept // NOLINT(google-explicit-constructor)
            : x(static_cast<float>(+px)),
              y(static_cast<float>(+py)) {
        }

        /// Any point type ({x, y}, x() and y()), Nuklear's nk_vec2 included; not a rectangle
        template<detail::vector2_like P>
            requires (!detail::rect_like<P> && !std::same_as<P, point>)
        constexpr point(const P& p) noexcept // NOLINT(google-explicit-constructor)
            : point(detail::to_nk_vec2(p).x, detail::to_nk_vec2(p).y) {
        }

        constexpr operator struct nk_vec2() const noexcept { // NOLINT(google-explicit-constructor)
            return {x, y};
        }

        /// The point in a program's own type (fields `x`, `y`), whole numbers truncated (§26.1)
        template<typename P>
        [[nodiscard]] constexpr P to() const noexcept {
            P p{};
            p.x = static_cast<decltype(p.x)>(x);
            p.y = static_cast<decltype(p.y)>(y);
            return p;
        }

        friend constexpr bool operator==(const point&, const point&) noexcept = default;
        friend constexpr point operator-(point a) noexcept { return {-a.x, -a.y}; }
        friend constexpr point operator+(point a, point b) noexcept { return {a.x + b.x, a.y + b.y}; }
        friend constexpr point operator-(point a, point b) noexcept { return {a.x - b.x, a.y - b.y}; }
        friend constexpr point operator*(point a, float k) noexcept { return {a.x * k, a.y * k}; }
        friend constexpr point operator*(float k, point a) noexcept { return {a.x * k, a.y * k}; }
    };

    /// A size: `w`, `h`
    struct size {
        float w{0};
        float h{0};

        constexpr size() noexcept = default;

        /// `{w, h}` written in place, of any numbers
        template<detail::coordinate W, detail::coordinate H>
        constexpr size(W pw, H ph) noexcept // NOLINT(google-explicit-constructor)
            : w(static_cast<float>(+pw)),
              h(static_cast<float>(+ph)) {
        }

        /// Any size type ({w, h}, {width, height}, their methods) or {x, y} type, Nuklear's nk_vec2 included; not
        /// nkx::point (its x and y are a position)
        template<detail::dimension2_like S>
            requires (!std::same_as<S, size> && !std::same_as<S, point>) // a position isn't a size
        constexpr size(const S& s) noexcept // NOLINT(google-explicit-constructor)
            : size(detail::to_nk_size(s).x, detail::to_nk_size(s).y) {
        }

        /// Nuklear's vec2 for a size: `x` the width, `y` the height
        constexpr operator struct nk_vec2() const noexcept { // NOLINT(google-explicit-constructor)
            return {w, h};
        }

        /// The size in a program's own type (fields `w`, `h` or `width`, `height`), whole numbers truncated
        template<typename S>
        [[nodiscard]] constexpr S to() const noexcept {
            S s{};
            if constexpr (requires { s.w; }) {
                s.w = static_cast<decltype(s.w)>(w);
                s.h = static_cast<decltype(s.h)>(h);
            } else {
                s.width = static_cast<decltype(s.width)>(w);
                s.height = static_cast<decltype(s.height)>(h);
            }
            return s;
        }

        friend constexpr bool operator==(const size&, const size&) noexcept = default;
    };

    /// A rectangle: `x`, `y` its top-left corner, `w`, `h` its size
    struct rect {
        float x{0};
        float y{0};
        float w{0};
        float h{0};

        constexpr rect() noexcept = default;

        /// `{x, y, w, h}` written in place, of any numbers
        template<detail::coordinate X, detail::coordinate Y, detail::coordinate W, detail::coordinate H>
        constexpr rect(X px, Y py, W pw, H ph) noexcept // NOLINT(google-explicit-constructor)
            : x(static_cast<float>(+px)),
              y(static_cast<float>(+py)),
              w(static_cast<float>(+pw)),
              h(static_cast<float>(+ph)) {
        }

        /// A corner and a size
        constexpr rect(point at, nkx::size dims) noexcept
            : x(at.x),
              y(at.y),
              w(dims.w),
              h(dims.h) {
        }

        /// Any rectangle type ({x, y, w, h}, {x, y, width, height}, their methods), Nuklear's nk_rect included
        template<detail::rect_like R>
            requires (!std::same_as<R, rect>)
        constexpr rect(const R& r) noexcept // NOLINT(google-explicit-constructor)
            : rect(detail::to_nk_rect(r).x, detail::to_nk_rect(r).y, detail::to_nk_rect(r).w, detail::to_nk_rect(r).h) {
        }

        constexpr operator struct nk_rect() const noexcept { // NOLINT(google-explicit-constructor)
            return {x, y, w, h};
        }

        /// A rectangle of `dims` centered on `center` (a circle's bounds, a handle's)
        [[nodiscard]] static constexpr rect around(point center, nkx::size dims) noexcept {
            return {center.x - dims.w / 2, center.y - dims.h / 2, dims.w, dims.h};
        }

        /// The rectangle in a program's own type (fields `x`, `y` and `w`, `h` or `width`, `height`), whole numbers
        /// truncated: `r.to<irect>()` (§26.1)
        template<typename R>
        [[nodiscard]] constexpr R to() const noexcept {
            R r{};
            r.x = static_cast<decltype(r.x)>(x);
            r.y = static_cast<decltype(r.y)>(y);
            if constexpr (requires { r.w; }) {
                r.w = static_cast<decltype(r.w)>(w);
                r.h = static_cast<decltype(r.h)>(h);
            } else {
                r.width = static_cast<decltype(r.width)>(w);
                r.height = static_cast<decltype(r.height)>(h);
            }
            return r;
        }

        [[nodiscard]] constexpr float right() const noexcept { return x + w; }
        [[nodiscard]] constexpr float bottom() const noexcept { return y + h; }
        [[nodiscard]] constexpr point position() const noexcept { return {x, y}; }
        [[nodiscard]] constexpr nkx::size extent() const noexcept { return {w, h}; }
        [[nodiscard]] constexpr point center() const noexcept { return {x + w / 2, y + h / 2}; }

        /// `p` in it, taken half-open: the left and top edges in, the right and bottom out (an empty one holds nothing)
        [[nodiscard]] constexpr bool contains(point p) const noexcept {
            return p.x >= x && p.y >= y && p.x < x + w && p.y < y + h;
        }

        /// `d` in from each side (out, negative), of any number; past the middle, empty at the middle
        template<detail::coordinate D>
        [[nodiscard]] constexpr rect inset(D d_arg) const noexcept {
            const float d = static_cast<float>(+d_arg);
            const float dx = std::min(d, w / 2), dy = std::min(d, h / 2);
            return {x + dx, y + dy, w - 2 * dx, h - 2 * dy};
        }

        /// Moved by `dx`, `dy`, of any numbers
        template<detail::coordinate DX, detail::coordinate DY>
        [[nodiscard]] constexpr rect moved(DX dx, DY dy) const noexcept {
            return {x + static_cast<float>(+dx), y + static_cast<float>(+dy), w, h};
        }

        /// Moved by `d`
        [[nodiscard]] constexpr rect moved(point d) const noexcept { return {x + d.x, y + d.y, w, h}; }
        /// No area
        [[nodiscard]] constexpr bool empty() const noexcept { return w <= 0 || h <= 0; }
        [[nodiscard]] constexpr rect with_width(float width) const noexcept { return {x, y, width, h}; }
        [[nodiscard]] constexpr rect with_height(float height) const noexcept { return {x, y, w, height}; }
        /// A rectangle of `dims` placed in this one by `where` (an axis left out: left, top), whole pixels
        [[nodiscard]] constexpr rect aligned(nkx::size dims, flags<align> where) const noexcept {
            float ax = x, ay = y;
            if (where.has(align::center)) {
                ax = x + static_cast<float>(static_cast<int>((w - dims.w) / 2));
            } else if (where.has(align::right)) {
                ax = right() - dims.w;
            }
            if (where.has(align::middle)) {
                ay = y + static_cast<float>(static_cast<int>((h - dims.h) / 2));
            } else if (where.has(align::bottom)) {
                ay = bottom() - dims.h;
            }
            return {ax, ay, dims.w, dims.h};
        }
        /// A rectangle of `dims` centered in this one (whole pixels: a dialog on the screen)
        [[nodiscard]] constexpr rect centered(nkx::size dims) const noexcept {
            return aligned(dims, align::center | align::middle);
        }
        /// Moved, its size kept, to lie in `area` as far as it fits (its top left inside when it is bigger)
        [[nodiscard]] constexpr rect clamped_into(const rect& area) const noexcept {
            const float cx = std::max(area.x, std::min(x, area.right() - w));
            const float cy = std::max(area.y, std::min(y, area.bottom() - h));
            return {cx, cy, w, h};
        }

        /// The part both cover; empty (at the nearer corner) when they don't meet
        [[nodiscard]] constexpr rect intersection(const rect& o) const noexcept {
            const float l = std::max(x, o.x), t = std::max(y, o.y);
            const float r = std::min(right(), o.right()), b = std::min(bottom(), o.bottom());
            return {l, t, std::max(0.0f, r - l), std::max(0.0f, b - t)};
        }

        friend constexpr bool operator==(const rect&, const rect&) noexcept = default;
    };

    namespace detail {
        /// A scroll offset as Nuklear keeps it (unsigned pixels) and as nkx gives it (a point, §29.4)
        [[nodiscard]] constexpr point from_scroll(nk_uint x, nk_uint y) noexcept {
            return {static_cast<float>(x), static_cast<float>(y)};
        }
        [[nodiscard]] inline nk_scroll to_scroll(point offset) {
            DEBUG_ENFORCE(offset.x >= 0 && offset.y >= 0 && "nkx: a scroll offset isn't negative");
            return {static_cast<nk_uint>(std::max(0.0f, offset.x)), static_cast<nk_uint>(std::max(0.0f, offset.y))};
        }
    }

    /**
     * @brief An optional value that takes braces: `{.offset = {0, -15}}` (std::optional's converting constructor is a
     * template, which can't deduce from braces). Otherwise std::optional: `value_or`, `*`, `has_value`, `= std::nullopt`
     * (docs/design/toolkit.md §25.2). Option fields of the geometry types hold it.
     */
    template<typename T>
    class optional : public std::optional<T> {
        public:
            using std::optional<T>::optional;

            constexpr optional() noexcept = default;
            constexpr optional(std::nullopt_t) noexcept {} // NOLINT(google-explicit-constructor)

            /// From a std::optional of the same type (the base's own constructors aren't inherited)
            constexpr optional(const std::optional<T>& other) : std::optional<T>(other) {} // NOLINT
            constexpr optional(std::optional<T>&& other) noexcept(std::is_nothrow_move_constructible_v<T>) // NOLINT
                : std::optional<T>(std::move(other)) {
            }

            /// The value itself
            constexpr optional(T value) noexcept(std::is_nothrow_move_constructible_v<T>) // NOLINT
                : std::optional<T>(std::move(value)) {
            }

            /// The value's own arguments, as braces give them (`{0, -15}`: a point; `{0, 0, 640, 480}`: a rectangle)
            template<typename A, typename B, typename... Rest>
                requires std::constructible_from<T, A, B, Rest...>
            constexpr optional(A&& a, B&& b, Rest&&... rest) // NOLINT(google-explicit-constructor)
                : std::optional<T>(std::in_place, std::forward<A>(a), std::forward<B>(b), std::forward<Rest>(rest)...) {
            }

            constexpr optional& operator=(std::nullopt_t) noexcept {
                this->reset();
                return *this;
            }

            /// Two of them compare as std::optional does (std's own operators can't tell this pair apart)
            friend constexpr bool operator==(const optional& a, const optional& b) {
                return static_cast<const std::optional<T>&>(a) == static_cast<const std::optional<T>&>(b);
            }
    };
}

