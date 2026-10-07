//
// Created by igor on 04/10/2026.
//

#pragma once

#include <algorithm>
#include <bit>
#include <concepts>
#include <limits>
#include <string_view>
#include <type_traits>
#include <utility>

#include <failsafe/enforce.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/color.hh>
#include <nuklearpp/detail/flags.hh>
#include <nuklearpp/detail/format.hh>
#include <nuklearpp/layout.hh>

namespace nkx {
    /**
     * @brief Text alignment inside a widget's cell: at most one horizontal and one vertical value.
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

    namespace detail {
        inline constexpr nk_flags horizontal_align_mask = NK_TEXT_ALIGN_LEFT | NK_TEXT_ALIGN_CENTERED | NK_TEXT_ALIGN_RIGHT;
        inline constexpr nk_flags vertical_align_mask = NK_TEXT_ALIGN_TOP | NK_TEXT_ALIGN_MIDDLE | NK_TEXT_ALIGN_BOTTOM;

        /// False if `a` has more than one value on an axis (e.g. left | right)
        [[nodiscard]] constexpr bool align_valid(flags <align> a) noexcept {
            const nk_flags raw = to_nk(a);
            return std::popcount(raw & horizontal_align_mask) <= 1 && std::popcount(raw & vertical_align_mask) <= 1;
        }

        /// Nuklear alignment flags for `a`, with left / middle filled in for a missing axis
        [[nodiscard]] constexpr nk_flags resolve_align(flags <align> a) noexcept {
            nk_flags raw = to_nk(a);
            if ((raw & horizontal_align_mask) == 0) {
                raw |= NK_TEXT_ALIGN_LEFT;
            }
            if ((raw & vertical_align_mask) == 0) {
                raw |= NK_TEXT_ALIGN_MIDDLE;
            }
            return raw;
        }

        /// A text color: set from any color type, or left unset to use the style's text color
        class text_color {
            public:
                constexpr text_color() noexcept = default;

                template<color_like Color>
                constexpr text_color(const Color& color) noexcept // NOLINT(google-explicit-constructor): `.color = c`
                    : m_color(to_nk_color(color)),
                      m_set(true) {
                }

                [[nodiscard]] constexpr bool is_set() const noexcept { return m_set; }

                [[nodiscard]] constexpr struct nk_color value_or(struct nk_color fallback) const noexcept {
                    return m_set ? m_color : fallback;
                }

                [[nodiscard]] struct nk_color resolve(const nk_context* ctx) const noexcept {
                    return m_set ? m_color : ctx->style.text.color;
                }

            private:
                struct nk_color m_color{};
                bool m_set{false};
        };

        /// Text length as Nuklear's int, and a non-null pointer even for empty text
        [[nodiscard]] inline int text_length(std::string_view text) noexcept {
            return static_cast <int>(std::min <std::size_t>(text.size(),
                                                           static_cast <std::size_t>(std::numeric_limits <int>::max())));
        }

        [[nodiscard]] inline const char* text_data(std::string_view text) noexcept {
            return text.empty() ? "" : text.data();
        }
    }

    /// Options of nkx::label: `nkx::label(ctx, {.align = nkx::align::right, .color = c}, ...)`
    struct label_options {
        flags <nkx::align> align{};  ///< default: left, vertically centered
        detail::text_color color{}; ///< default: the style's text color
    };

    /// Options of nkx::label_wrap: `nkx::label_wrap(ctx, {.color = c}, ...)`. Wrapped text has no alignment.
    struct label_wrap_options {
        detail::text_color color{}; ///< default: the style's text color
    };

    /**
     * @brief The result of a widget that only shows something (labels, images, rules): where it went, and whether
     * the mouse is over it: `if (nkx::label(ctx, "Port").hovered) nkx::tooltip(...)`
     */
    struct display_result {
        nkx::rect bounds{}; ///< the widget's cell
        bool hovered = false;    ///< the mouse is over the visible part of the cell
        bool entered = false;    ///< the mouse moved onto it this frame
        bool left = false;       ///< the mouse moved off it this frame
    };

    /// The former name of nkx::display_result
    using label_result = display_result;

    namespace detail {
        /// An alignment given alone: one nkx::align or a combination
        template<typename T>
        concept alignment_like = std::same_as <std::remove_cvref_t <T>, nkx::align> ||
                                 std::same_as <std::remove_cvref_t <T>, flags <nkx::align>>;
    }

    namespace detail {
        /// Runs a text call in the next cell and reports the cell and whether the mouse is over its visible part
        template<typename Call>
        display_result place_label(context_ref ctx, Call&& call) {
            const struct nk_rect cell = next_widget_bounds(ctx);
            const struct nk_rect clip = current_panel(ctx)->clip;
            std::forward <Call>(call)();
            const struct nk_input* in = &ctx.native()->input;
            const bool over = nk_input_is_mouse_hovering_rect(in, cell) && nk_input_is_mouse_hovering_rect(in, clip);
            const bool was_over = nk_input_is_mouse_prev_hovering_rect(in, cell) &&
                                  nk_input_is_mouse_prev_hovering_rect(in, clip);
            return display_result{cell, over, over && !was_over, was_over && !over};
        }
    }

    /**
     * @brief One line of text in the next cell of the row.
     *
     * The arguments are joined without separators: `nkx::label(ctx, "Volume: ", nkx::fixed(v, 1), " dB")`.
     * A single string is used as it is; anything else is formatted (numbers, bool, byte-sized integers as numbers,
     * optional, containers, wide strings as UTF-8...) into a reused buffer, so labels don't allocate every frame.
     * Text wider than the cell is cut at the last character that fits; use nkx::label_wrap for several lines.
     */
    template<typename... Args>
        requires (sizeof...(Args) > 0)
    display_result label(context_ref ctx, const label_options& options, const Args&... args) {
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::label must be used inside a window or group");
        DEBUG_ENFORCE(detail::align_valid(options.align) && "nkx::label: at most one horizontal and one vertical alignment");
        const std::string_view text = detail::to_text(args...);
        return detail::place_label(ctx, [&] {
            nk_text_colored(ctx.native(), detail::text_data(text), detail::text_length(text),
                            detail::resolve_align(options.align), options.color.resolve(ctx.native()));
        });
    }

    /// nkx::label with the default options
    template<typename First, typename... Rest>
        requires (!std::same_as <std::remove_cvref_t <First>, label_options>) && (!detail::alignment_like <First>) &&
                 (!detail::color_like <First>)
    display_result label(context_ref ctx, const First& first, const Rest&... rest) {
        return label(ctx, label_options{}, first, rest...);
    }

    /// nkx::label with only an alignment: `nkx::label(ctx, nkx::align::right, "Volume")`
    template<detail::alignment_like Alignment, typename... Args>
        requires (sizeof...(Args) > 0)
    display_result label(context_ref ctx, const Alignment& align, const Args&... args) {
        return label(ctx, label_options{.align = align}, args...);
    }

    /// nkx::label with only a color: `nkx::label(ctx, nk_rgb(255, 0, 0), "Error")`
    template<detail::color_like Color, typename... Args>
        requires (sizeof...(Args) > 0)
    display_result label(context_ref ctx, const Color& color, const Args&... args) {
        return label(ctx, label_options{.color = color}, args...);
    }

    /**
     * @brief Text broken into lines at spaces, in the next cell of the row.
     *
     * Lines start at the top-left of the cell; alignment doesn't apply. The cell's height decides how many lines
     * show: lines that don't fit are dropped, and the row doesn't grow, so give the row an explicit height.
     * Arguments are joined as in nkx::label.
     */
    template<typename... Args>
        requires (sizeof...(Args) > 0)
    display_result label_wrap(context_ref ctx, const label_wrap_options& options, const Args&... args) {
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::label_wrap must be used inside a window or group");
        const std::string_view text = detail::to_text(args...);
        return detail::place_label(ctx, [&] {
            nk_text_wrap_colored(ctx.native(), detail::text_data(text), detail::text_length(text),
                                 options.color.resolve(ctx.native()));
        });
    }

    /// nkx::label_wrap with the default options
    template<typename First, typename... Rest>
        requires (!std::same_as <std::remove_cvref_t <First>, label_wrap_options>) && (!detail::color_like <First>)
    display_result label_wrap(context_ref ctx, const First& first, const Rest&... rest) {
        return label_wrap(ctx, label_wrap_options{}, first, rest...);
    }

    /// nkx::label_wrap with only a color
    template<detail::color_like Color, typename... Args>
        requires (sizeof...(Args) > 0)
    display_result label_wrap(context_ref ctx, const Color& color, const Args&... args) {
        return label_wrap(ctx, label_wrap_options{.color = color}, args...);
    }
}
