//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file label.hh
 * @brief Text labels: one-line and wrapped text, their options, and the result display widgets report.
 *
 * nkx::label() places one line of text in the next cell of the current row, nkx::label_wrap() text broken into
 * lines. Both join their arguments without separators, formatting non-string values (numbers, bool, optional,
 * containers, ...) into a reused per-thread buffer, so labels don't allocate every frame. An optional leading
 * argument sets the alignment and color (nkx::label_options, an alignment alone, or a color alone). They return an
 * nkx::display_result: the cell and whether the mouse is over it, e.g. to show a tooltip.
 *
 * @code
 * nkx_row(ctx, 22, nkx::px(80), nkx::fill) {
 *     nkx::label(ctx, nkx::align::right, "Volume:");
 *     nkx::label(ctx, nkx::fixed(volume, 1), " dB");
 * }
 * @endcode
 */

#include <algorithm>
#include <bit>
#include <concepts>
#include <limits>
#include <string_view>
#include <type_traits>
#include <utility>

#include <failsafe/enforce.hh>
#include <nuklearpp/color.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/color.hh>
#include <nuklearpp/detail/flags.hh>
#include <nuklearpp/detail/format.hh>
#include <nuklearpp/layout.hh>

namespace nkx {

    namespace detail {
        /// The horizontal alignment bits of Nuklear's text flags.
        inline constexpr nk_flags horizontal_align_mask = NK_TEXT_ALIGN_LEFT | NK_TEXT_ALIGN_CENTERED | NK_TEXT_ALIGN_RIGHT;
        /// The vertical alignment bits of Nuklear's text flags.
        inline constexpr nk_flags vertical_align_mask = NK_TEXT_ALIGN_TOP | NK_TEXT_ALIGN_MIDDLE | NK_TEXT_ALIGN_BOTTOM;

        /// False if `a` has more than one value on an axis (e.g. left | right).
        [[nodiscard]] constexpr bool align_valid(flags <align> a) noexcept {
            const nk_flags raw = to_nk(a);
            return std::popcount(raw & horizontal_align_mask) <= 1 && std::popcount(raw & vertical_align_mask) <= 1;
        }

        /// Nuklear alignment flags for `a`, with left / middle filled in for a missing axis.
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

        /// Text length as Nuklear's int, clamped to INT_MAX.
        [[nodiscard]] inline int text_length(std::string_view text) noexcept {
            return static_cast <int>(std::min <std::size_t>(text.size(),
                                                           static_cast <std::size_t>(std::numeric_limits <int>::max())));
        }

        /// The text's pointer, non-null even for empty text.
        [[nodiscard]] inline const char* text_data(std::string_view text) noexcept {
            return text.empty() ? "" : text.data();
        }
    }

    /// Options of nkx::label: `nkx::label(ctx, {.align = nkx::align::right, .color = c}, ...)`.
    struct label_options {
        flags <nkx::align> align{};  ///< The text's alignment; empty (the default) means left, vertically centered.
        nkx::optional<nkx::color> color{}; ///< The text color; empty (the default) means the style's text color.
    };

    /// Options of nkx::label_wrap: `nkx::label_wrap(ctx, {.color = c}, ...)`. Wrapped text has no alignment.
    struct label_wrap_options {
        nkx::optional<nkx::color> color{}; ///< The text color; empty (the default) means the style's text color.
    };

    /**
     * @brief The result of a widget that only shows something (labels, images, rules): where it went, and whether
     * the mouse is over it: `if (nkx::label(ctx, "Port").hovered) nkx::tooltip(...)`.
     *
     * The mouse flags follow the same rules as other widgets: they stay false inside an nkx::disabled block and in a
     * read-only window (one another window covers). Outside a window everything is empty.
     */
    struct display_result {
        nkx::rect bounds{}; ///< The widget's cell, in screen coordinates.
        bool hovered = false;    ///< The mouse is over the visible (not clipped) part of the cell.
        bool entered = false;    ///< The mouse moved onto the visible part of the cell this frame.
        bool exited = false;       ///< The mouse moved off the visible part of the cell this frame.
    };

    namespace detail {
        /// An alignment given alone: one nkx::align or a combination.
        template<typename T>
        concept alignment_like = std::same_as <std::remove_cvref_t <T>, nkx::align> ||
                                 std::same_as <std::remove_cvref_t <T>, flags <nkx::align>>;
    }

    namespace detail {
        /// Runs a text call in the next cell and reports the cell and whether the mouse is over its visible part,
        /// as the other widgets see the mouse: not in a disabled scope, nor in a read-only window (Nuklear's mark on
        /// a window another covers).
        template<typename Call>
        display_result place_label(context_ref ctx, Call&& call) {
            const nk_context* native = ctx.native();
            if (current_panel(native) == nullptr) {
                return {}; // outside a window: nothing done, the empty result
            }
            const struct nk_rect cell = next_widget_bounds(ctx);
            const struct nk_rect clip = current_panel(ctx)->clip;
            const bool takes_input = !native->current->widgets_disabled &&
                                     (native->current->layout->flags & NK_WINDOW_ROM) == 0;
            std::forward <Call>(call)();
            const struct nk_input* in = &native->input;
            const bool over = takes_input && nk_input_is_mouse_hovering_rect(in, cell) &&
                              nk_input_is_mouse_hovering_rect(in, clip);
            const bool was_over = takes_input && nk_input_is_mouse_prev_hovering_rect(in, cell) &&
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
     *
     * @param ctx The context.
     * @param options Alignment and color.
     * @param args The pieces of text, at least one.
     * @return The cell and the mouse state over it.
     * @pre Inside a window or group, and `options.align` has at most one horizontal and one vertical alignment.
     *      Checked by DEBUG_ENFORCE; outside a window, release builds place nothing and return an empty result.
     */
    template<typename... Args>
        requires (sizeof...(Args) > 0)
    display_result label(context_ref ctx, const label_options& options, const Args&... args) {
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::label must be used inside a window or group");
        DEBUG_ENFORCE(detail::align_valid(options.align) && "nkx::label: at most one horizontal and one vertical alignment");
        const std::string_view text = detail::to_text(args...);
        return detail::place_label(ctx, [&] {
            nk_text_colored(ctx.native(), detail::text_data(text), detail::text_length(text),
                            detail::resolve_align(options.align), options.color.value_or(ctx.native()->style.text.color));
        });
    }

    /**
     * @brief As above, with the default options: `nkx::label(ctx, "Name: ", name)`.
     * @param ctx The context.
     * @param first The first piece of text.
     * @param rest The other pieces.
     * @return The cell and the mouse state over it.
     */
    template<typename First, typename... Rest>
        requires (!std::same_as <std::remove_cvref_t <First>, label_options>) && (!detail::alignment_like <First>) &&
                 (!detail::color_like <First>)
    display_result label(context_ref ctx, const First& first, const Rest&... rest) {
        return label(ctx, label_options{}, first, rest...);
    }

    /**
     * @brief As above, with only an alignment: `nkx::label(ctx, nkx::align::right, "Volume")`.
     * @param ctx The context.
     * @param align The alignment.
     * @param args The pieces of text.
     * @return The cell and the mouse state over it.
     */
    template<detail::alignment_like Alignment, typename... Args>
        requires (sizeof...(Args) > 0)
    display_result label(context_ref ctx, const Alignment& align, const Args&... args) {
        return label(ctx, label_options{.align = align}, args...);
    }

    /**
     * @brief As above, with only a color: `nkx::label(ctx, nk_rgb(255, 0, 0), "Error")`.
     * @param ctx The context.
     * @param color The text color, of any color type.
     * @param args The pieces of text.
     * @return The cell and the mouse state over it.
     */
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
     *
     * @param ctx The context.
     * @param options The color.
     * @param args The pieces of text, at least one.
     * @return The cell and the mouse state over it.
     * @pre Inside a window or group. Checked by DEBUG_ENFORCE; release builds place nothing and return an empty
     *      result.
     */
    template<typename... Args>
        requires (sizeof...(Args) > 0)
    display_result label_wrap(context_ref ctx, const label_wrap_options& options, const Args&... args) {
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::label_wrap must be used inside a window or group");
        const std::string_view text = detail::to_text(args...);
        return detail::place_label(ctx, [&] {
            nk_text_wrap_colored(ctx.native(), detail::text_data(text), detail::text_length(text),
                                 options.color.value_or(ctx.native()->style.text.color));
        });
    }

    /**
     * @brief As above, with the default options.
     * @param ctx The context.
     * @param first The first piece of text.
     * @param rest The other pieces.
     * @return The cell and the mouse state over it.
     */
    template<typename First, typename... Rest>
        requires (!std::same_as <std::remove_cvref_t <First>, label_wrap_options>) && (!detail::color_like <First>)
    display_result label_wrap(context_ref ctx, const First& first, const Rest&... rest) {
        return label_wrap(ctx, label_wrap_options{}, first, rest...);
    }

    /**
     * @brief As above, with only a color.
     * @param ctx The context.
     * @param color The text color, of any color type.
     * @param args The pieces of text.
     * @return The cell and the mouse state over it.
     */
    template<detail::color_like Color, typename... Args>
        requires (sizeof...(Args) > 0)
    display_result label_wrap(context_ref ctx, const Color& color, const Args&... args) {
        return label_wrap(ctx, label_wrap_options{.color = color}, args...);
    }
}
