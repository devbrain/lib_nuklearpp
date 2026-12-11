#pragma once

/**
 * @file nuklearpp/geometry.hh
 * @brief The geometry value types nkx::point, nkx::size and nkx::rect, the nkx::align flags and nkx::optional.
 *
 * The geometry types hold floats, as Nuklear's do. They are built implicitly from braces of any numbers
 * (`{10, 20, 100, 30}`) and from any type with the matching members or getters (an integer rectangle of your own,
 * SDL's, Nuklear's), and they convert implicitly to Nuklear's nk_rect and nk_vec2. Function parameters, option
 * fields, results and painter views use them, so a program's own types can be passed anywhere without explicit
 * conversions, and results can be turned back into them with `to<T>()`.
 *
 * @code
 * nkx::rect bounds{10, 20, 300, 200};
 * nkx::rect dialog = screen.centered({320, 240});
 * SDL_Rect r = dialog.inset(4).to<SDL_Rect>();
 * if (bounds.contains(mouse)) { ... }
 * @endcode
 *
 * nkx::optional is std::optional with one addition: it can be initialized from braces holding the value's own
 * constructor arguments, so option structs can be written `{.offset = {0, -15}}`.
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

    /**
     * @brief Alignment of text in a widget's cell, or of a rectangle inside another (rect::aligned).
     *
     * A flag set (combine with `|`) holding at most one horizontal value (left, center, right) and at most one
     * vertical value (top, middle, bottom). For text, a missing axis defaults to left and middle, so `align::right`
     * means right and vertically centered (Nuklear's own default for a missing vertical value is top). For
     * rect::aligned, a missing axis defaults to left and top.
     */
    enum class align : nk_flags {
        left   = NK_TEXT_ALIGN_LEFT,     ///< Against the left edge.
        center = NK_TEXT_ALIGN_CENTERED, ///< Centered horizontally.
        right  = NK_TEXT_ALIGN_RIGHT,    ///< Against the right edge.
        top    = NK_TEXT_ALIGN_TOP,      ///< Against the top edge.
        middle = NK_TEXT_ALIGN_MIDDLE,   ///< Centered vertically.
        bottom = NK_TEXT_ALIGN_BOTTOM    ///< Against the bottom edge.
    };

    /// Makes nkx::align a flag set: `align::right | align::bottom` is an nkx::flags<align>.
    NKX_DECLARE_FLAGS(align);

    /**
     * @brief A point or a 2D offset: `x`, `y`, in pixels.
     *
     * Converts implicitly from braces of any two numbers and from any point type (members or getters `x`, `y`),
     * and to Nuklear's nk_vec2. Supports `+`, `-` (binary and unary) and scaling by a float.
     */
    struct point {
        float x{0}; ///< Horizontal coordinate.
        float y{0}; ///< Vertical coordinate.

        /// The origin, (0, 0).
        constexpr point() noexcept = default;

        /// `{x, y}` written in place, of any numbers (integers, floats, unscoped enum constants).
        template<detail::coordinate X, detail::coordinate Y>
        constexpr point(X px, Y py) noexcept // NOLINT(google-explicit-constructor)
            : x(static_cast<float>(+px)),
              y(static_cast<float>(+py)) {
        }

        /// From any point type (members `x`, `y` or getters `x()`, `y()`), Nuklear's nk_vec2 included; a rectangle
        /// type is not accepted.
        template<detail::vector2_like P>
            requires (!detail::rect_like<P> && !std::same_as<P, point>)
        constexpr point(const P& p) noexcept // NOLINT(google-explicit-constructor)
            : point(detail::to_nk_vec2(p).x, detail::to_nk_vec2(p).y) {
        }

        /// Converts to Nuklear's nk_vec2.
        constexpr operator struct nk_vec2() const noexcept { // NOLINT(google-explicit-constructor)
            return {x, y};
        }

        /**
         * @brief Returns the point in a program's own type.
         *
         * P is value-initialized and its `x` and `y` fields are assigned with static_cast, so integer fields get the
         * coordinates truncated toward zero.
         *
         * @tparam P A default-constructible type with assignable fields `x` and `y`.
         */
        template<typename P>
        [[nodiscard]] constexpr P to() const noexcept {
            P p{};
            p.x = static_cast<decltype(p.x)>(x);
            p.y = static_cast<decltype(p.y)>(y);
            return p;
        }

        /// Exact comparison of both coordinates.
        friend constexpr bool operator==(const point&, const point&) noexcept = default;
        /// Returns the point mirrored through the origin.
        friend constexpr point operator-(point a) noexcept { return {-a.x, -a.y}; }
        /// Returns the component-wise sum.
        friend constexpr point operator+(point a, point b) noexcept { return {a.x + b.x, a.y + b.y}; }
        /// Returns the component-wise difference.
        friend constexpr point operator-(point a, point b) noexcept { return {a.x - b.x, a.y - b.y}; }
        /// Returns `a` with both coordinates multiplied by `k`.
        friend constexpr point operator*(point a, float k) noexcept { return {a.x * k, a.y * k}; }
        /// Returns `a` with both coordinates multiplied by `k`.
        friend constexpr point operator*(float k, point a) noexcept { return {a.x * k, a.y * k}; }
    };

    /**
     * @brief A size: width `w` and height `h`, in pixels.
     *
     * Converts implicitly from braces of any two numbers, from any size type (`w`/`h` or `width`/`height`, as members
     * or getters) and from any `{x, y}` vector type other than nkx::point, and to Nuklear's nk_vec2 (x the width, y the
     * height).
     */
    struct size {
        float w{0}; ///< Width.
        float h{0}; ///< Height.

        /// An empty size, 0 by 0.
        constexpr size() noexcept = default;

        /// `{w, h}` written in place, of any numbers (integers, floats, unscoped enum constants).
        template<detail::coordinate W, detail::coordinate H>
        constexpr size(W pw, H ph) noexcept // NOLINT(google-explicit-constructor)
            : w(static_cast<float>(+pw)),
              h(static_cast<float>(+ph)) {
        }

        /// From any size type (`w`/`h` or `width`/`height`, as members or getters) or `{x, y}` vector type, Nuklear's
        /// nk_vec2 included; nkx::point is not accepted, since its x and y are a position.
        template<detail::dimension2_like S>
            requires (!std::same_as<S, size> && !std::same_as<S, point>) // a position isn't a size
        constexpr size(const S& s) noexcept // NOLINT(google-explicit-constructor)
            : size(detail::to_nk_size(s).x, detail::to_nk_size(s).y) {
        }

        /// Converts to Nuklear's nk_vec2: `x` is the width, `y` the height.
        constexpr operator struct nk_vec2() const noexcept { // NOLINT(google-explicit-constructor)
            return {w, h};
        }

        /**
         * @brief Returns the size in a program's own type.
         *
         * S is value-initialized and its `w` and `h` fields (or, if it has no `w`, its `width` and `height` fields) are
         * assigned with static_cast, so integer fields get the values truncated toward zero.
         *
         * @tparam S A default-constructible type with assignable fields `w`, `h` or `width`, `height`.
         */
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

        /// Exact comparison of both dimensions.
        friend constexpr bool operator==(const size&, const size&) noexcept = default;
    };

    /**
     * @brief A rectangle: top-left corner `x`, `y` and size `w`, `h`, in pixels.
     *
     * Converts implicitly from braces of any four numbers and from any rectangle type (a position plus `w`/`h` or
     * `width`/`height`, as members or getters), and to Nuklear's nk_rect. Containment is half-open: the left and top
     * edges are inside, the right and bottom edges outside.
     */
    struct rect {
        float x{0}; ///< Left edge.
        float y{0}; ///< Top edge.
        float w{0}; ///< Width.
        float h{0}; ///< Height.

        /// An empty rectangle at the origin.
        constexpr rect() noexcept = default;

        /// `{x, y, w, h}` written in place, of any numbers (integers, floats, unscoped enum constants).
        template<detail::coordinate X, detail::coordinate Y, detail::coordinate W, detail::coordinate H>
        constexpr rect(X px, Y py, W pw, H ph) noexcept // NOLINT(google-explicit-constructor)
            : x(static_cast<float>(+px)),
              y(static_cast<float>(+py)),
              w(static_cast<float>(+pw)),
              h(static_cast<float>(+ph)) {
        }

        /// A rectangle with its top-left corner at `at` and size `dims`.
        constexpr rect(point at, nkx::size dims) noexcept
            : x(at.x),
              y(at.y),
              w(dims.w),
              h(dims.h) {
        }

        /// From any rectangle type (`x`, `y` with `w`, `h` or `width`, `height`, as members or getters), Nuklear's
        /// nk_rect included.
        template<detail::rect_like R>
            requires (!std::same_as<R, rect>)
        constexpr rect(const R& r) noexcept // NOLINT(google-explicit-constructor)
            : rect(detail::to_nk_rect(r).x, detail::to_nk_rect(r).y, detail::to_nk_rect(r).w, detail::to_nk_rect(r).h) {
        }

        /// Converts to Nuklear's nk_rect.
        constexpr operator struct nk_rect() const noexcept { // NOLINT(google-explicit-constructor)
            return {x, y, w, h};
        }

        /**
         * @brief Returns a rectangle of size `dims` centered on `center` (a circle's bounds, a drag handle's).
         * @param center The center of the result.
         * @param dims   The size of the result.
         */
        [[nodiscard]] static constexpr rect around(point center, nkx::size dims) noexcept {
            return {center.x - dims.w / 2, center.y - dims.h / 2, dims.w, dims.h};
        }

        /**
         * @brief Returns the rectangle in a program's own type: `r.to<SDL_Rect>()`.
         *
         * R is value-initialized and its `x`, `y` and `w`, `h` fields (or, if it has no `w`, its `width` and `height`
         * fields) are assigned with static_cast, so integer fields get the values truncated toward zero.
         *
         * @tparam R A default-constructible type with assignable fields `x`, `y` and `w`, `h` or `width`, `height`.
         */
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

        /// Returns the right edge, `x + w` (just outside the rectangle).
        [[nodiscard]] constexpr float right() const noexcept { return x + w; }
        /// Returns the bottom edge, `y + h` (just outside the rectangle).
        [[nodiscard]] constexpr float bottom() const noexcept { return y + h; }
        /// Returns the top-left corner.
        [[nodiscard]] constexpr point position() const noexcept { return {x, y}; }
        /// Returns the size.
        [[nodiscard]] constexpr nkx::size extent() const noexcept { return {w, h}; }
        /// Returns the center point (not rounded).
        [[nodiscard]] constexpr point center() const noexcept { return {x + w / 2, y + h / 2}; }

        /// Returns true if `p` lies inside, taken half-open: the left and top edges are in, the right and bottom edges
        /// out. An empty rectangle contains no point.
        [[nodiscard]] constexpr bool contains(point p) const noexcept {
            return p.x >= x && p.y >= y && p.x < x + w && p.y < y + h;
        }

        /**
         * @brief Returns the rectangle shrunk by `d_arg` on each side (grown for a negative value).
         *
         * An inset larger than half the width or height stops at the middle, giving an empty rectangle there.
         *
         * @param d_arg The inset in pixels, of any number type.
         */
        template<detail::coordinate D>
        [[nodiscard]] constexpr rect inset(D d_arg) const noexcept {
            const float d = static_cast<float>(+d_arg);
            const float dx = std::min(d, w / 2), dy = std::min(d, h / 2);
            return {x + dx, y + dy, w - 2 * dx, h - 2 * dy};
        }

        /// Returns the rectangle moved by `dx`, `dy` (of any number types), its size kept.
        template<detail::coordinate DX, detail::coordinate DY>
        [[nodiscard]] constexpr rect moved(DX dx, DY dy) const noexcept {
            return {x + static_cast<float>(+dx), y + static_cast<float>(+dy), w, h};
        }

        /// Returns the rectangle moved by the offset `d`, its size kept.
        [[nodiscard]] constexpr rect moved(point d) const noexcept { return {x + d.x, y + d.y, w, h}; }
        /// Returns true if the rectangle has no area (a width or height of 0 or less).
        [[nodiscard]] constexpr bool empty() const noexcept { return w <= 0 || h <= 0; }
        /// Returns a copy with the width replaced by `width`.
        [[nodiscard]] constexpr rect with_width(float width) const noexcept { return {x, y, width, h}; }
        /// Returns a copy with the height replaced by `height`.
        [[nodiscard]] constexpr rect with_height(float height) const noexcept { return {x, y, w, height}; }
        /**
         * @brief Returns a rectangle of size `dims` placed inside this one according to `where`.
         *
         * A missing axis means left or top. Centering offsets are rounded down to whole pixels (as canvas text is
         * centered); right and bottom placement are exact. A `dims` larger than this rectangle overhangs it.
         *
         * @param dims  The size of the result.
         * @param where At most one horizontal and one vertical nkx::align value.
         */
        [[nodiscard]] constexpr rect aligned(nkx::size dims, flags<align> where) const noexcept {
            // (std::floor isn't constexpr before C++23)
            const auto floor_px = [](float v) {
                const auto t = static_cast<float>(static_cast<int>(v));
                return t > v ? t - 1 : t;
            };
            float ax = x, ay = y;
            if (where.has(align::center)) {
                ax = x + floor_px((w - dims.w) / 2);
            } else if (where.has(align::right)) {
                ax = right() - dims.w;
            }
            if (where.has(align::middle)) {
                ay = y + floor_px((h - dims.h) / 2);
            } else if (where.has(align::bottom)) {
                ay = bottom() - dims.h;
            }
            return {ax, ay, dims.w, dims.h};
        }
        /// Returns a rectangle of size `dims` centered in this one, its offset rounded down to whole pixels (a dialog
        /// on the screen).
        [[nodiscard]] constexpr rect centered(nkx::size dims) const noexcept {
            return aligned(dims, align::center | align::middle);
        }
        /// Returns the rectangle moved, its size kept, to lie inside `area` as far as it fits; when it is bigger than
        /// `area`, its top-left corner is kept inside.
        [[nodiscard]] constexpr rect clamped_into(const rect& area) const noexcept {
            const float cx = std::max(area.x, std::min(x, area.right() - w));
            const float cy = std::max(area.y, std::min(y, area.bottom() - h));
            return {cx, cy, w, h};
        }

        /// Returns the area both rectangles cover; when they don't overlap, the result has a zero width or height.
        [[nodiscard]] constexpr rect intersection(const rect& o) const noexcept {
            const float l = std::max(x, o.x), t = std::max(y, o.y);
            const float r = std::min(right(), o.right()), b = std::min(bottom(), o.bottom());
            return {l, t, std::max(0.0f, r - l), std::max(0.0f, b - t)};
        }

        /// Exact comparison of all four values.
        friend constexpr bool operator==(const rect&, const rect&) noexcept = default;
    };

    namespace detail {
        /// Converts a scroll offset from Nuklear's form (unsigned pixels) to nkx's (a point).
        [[nodiscard]] constexpr point from_scroll(nk_uint x, nk_uint y) noexcept {
            return {static_cast<float>(x), static_cast<float>(y)};
        }
        /// Converts a scroll offset from a point to Nuklear's nk_scroll; negative values (rejected by a debug check)
        /// become 0.
        [[nodiscard]] inline nk_scroll to_scroll(point offset) {
            DEBUG_ENFORCE(offset.x >= 0 && offset.y >= 0 && "nkx: a scroll offset isn't negative");
            return {static_cast<nk_uint>(std::max(0.0f, offset.x)), static_cast<nk_uint>(std::max(0.0f, offset.y))};
        }
    }

    /**
     * @brief std::optional that can also be initialized from braces holding the value's constructor arguments.
     *
     * With std::optional, `{.offset = {0, -15}}` doesn't compile: its converting constructor is a template, which
     * can't deduce a type from braces. nkx::optional adds a constructor taking the value's own arguments, so option
     * structs whose fields hold an optional point, size or rectangle can be written with plain braces. Everything else
     * is std::optional's: `value_or`, `*`, `has_value`, `= std::nullopt`, and its converting constructor (inherited),
     * so an option field takes whatever converts to T, as the matching function parameter does (a color type for an
     * optional nkx::color, a point type for an optional nkx::point).
     *
     * @tparam T The value type.
     */
    template<typename T>
    class optional : public std::optional<T> {
        public:
            using std::optional<T>::optional;

            /// An empty optional.
            constexpr optional() noexcept = default;
            /// An empty optional, from std::nullopt.
            constexpr optional(std::nullopt_t) noexcept {} // NOLINT(google-explicit-constructor)

            /// Copies a std::optional of the same type (the base's copy constructor isn't inherited).
            constexpr optional(const std::optional<T>& other) : std::optional<T>(other) {} // NOLINT
            /// Moves from a std::optional of the same type.
            constexpr optional(std::optional<T>&& other) noexcept(std::is_nothrow_move_constructible_v<T>) // NOLINT
                : std::optional<T>(std::move(other)) {
            }

            /// Holds `value`.
            constexpr optional(T value) noexcept(std::is_nothrow_move_constructible_v<T>) // NOLINT
                : std::optional<T>(std::move(value)) {
            }

            /// Holds a T constructed in place from two or more arguments, as braces give them (`{0, -15}` for a point,
            /// `{0, 0, 640, 480}` for a rectangle).
            template<typename A, typename B, typename... Rest>
                requires std::constructible_from<T, A, B, Rest...>
            constexpr optional(A&& a, B&& b, Rest&&... rest) // NOLINT(google-explicit-constructor)
                : std::optional<T>(std::in_place, std::forward<A>(a), std::forward<B>(b), std::forward<Rest>(rest)...) {
            }

            /// Empties the optional; returns `*this`.
            constexpr optional& operator=(std::nullopt_t) noexcept {
                this->reset();
                return *this;
            }

            /// Compares as std::optional does: equal if both are empty, or both hold equal values (std's own operators
            /// are ambiguous for this pair).
            friend constexpr bool operator==(const optional& a, const optional& b) {
                return static_cast<const std::optional<T>&>(a) == static_cast<const std::optional<T>&>(b);
            }
    };
}

