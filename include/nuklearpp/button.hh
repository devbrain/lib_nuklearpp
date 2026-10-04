//
// Created by igor on 04/10/2026.
//

#pragma once

#include <concepts>
#include <cstddef>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include <failsafe/enforce.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/color.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/style.hh>

namespace nk {
    /// The symbols Nuklear draws on buttons
    enum class symbol {
        x                      = NK_SYMBOL_X,
        underscore             = NK_SYMBOL_UNDERSCORE,
        circle_solid           = NK_SYMBOL_CIRCLE_SOLID,
        circle_outline         = NK_SYMBOL_CIRCLE_OUTLINE,
        rect_solid             = NK_SYMBOL_RECT_SOLID,
        rect_outline           = NK_SYMBOL_RECT_OUTLINE,
        triangle_up            = NK_SYMBOL_TRIANGLE_UP,
        triangle_down          = NK_SYMBOL_TRIANGLE_DOWN,
        triangle_left          = NK_SYMBOL_TRIANGLE_LEFT,
        triangle_right         = NK_SYMBOL_TRIANGLE_RIGHT,
        plus                   = NK_SYMBOL_PLUS,
        minus                  = NK_SYMBOL_MINUS,
        triangle_up_outline    = NK_SYMBOL_TRIANGLE_UP_OUTLINE,
        triangle_down_outline  = NK_SYMBOL_TRIANGLE_DOWN_OUTLINE,
        triangle_left_outline  = NK_SYMBOL_TRIANGLE_LEFT_OUTLINE,
        triangle_right_outline = NK_SYMBOL_TRIANGLE_RIGHT_OUTLINE
    };

    /**
     * @brief When a button fires.
     *
     * - configured: the build's setting, on release unless built with NUKLEARPP_BUTTON_TRIGGER_ON_RELEASE=OFF
     * - press:      the frame the mouse button goes down over the button
     * - release:    when the mouse button is released over the button after a press that started over it
     *               (needs the default build setting)
     */
    enum class trigger {
        configured,
        press,
        release
    };

    /// Options of nk::button: `nk::button(ctx, {.repeat = true}, nk::symbol::plus)`
    struct button_options {
        flags <nk::align> align{};               ///< text-only buttons; default: the style's (centered)
        bool repeat = false;                     ///< fire every frame while held (rate follows the frame rate)
        nk::trigger trigger = nk::trigger::configured;
    };

    /**
     * @brief What happened to a button this frame. Tests as `clicked`: `if (nk::button(ctx, "OK")) { ... }`.
     *
     * A button scrolled out of view reports nothing (all false); a disabled or read-only one never fires and
     * reports no hover state.
     */
    struct button_result {
        bool clicked = false; ///< fired this frame
        bool hovered = false; ///< the mouse is over it
        bool active = false;  ///< held down
        bool entered = false; ///< the mouse moved onto it this frame
        bool left = false;    ///< the mouse moved off it this frame (computed here: Nuklear's flag is unreliable)

        [[nodiscard]] constexpr explicit operator bool() const noexcept {
            return clicked;
        }
    };

    namespace detail {
        template<typename T>
        inline constexpr bool is_symbol_v = std::same_as <std::remove_cvref_t <T>, symbol>;

        /// Where a symbol sits among the button's arguments: first (left of the text), last (right of it), none
        enum class symbol_position {
            none,
            first,
            last
        };

        template<typename... Args>
        [[nodiscard]] consteval symbol_position find_symbol() {
            constexpr std::size_t count = sizeof...(Args);
            constexpr std::size_t symbols = (std::size_t{0} + ... + (is_symbol_v <Args> ? 1u : 0u));
            static_assert(symbols <= 1, "nk::button: at most one symbol");
            if constexpr (symbols == 0) {
                return symbol_position::none;
            } else {
                using first = std::tuple_element_t <0, std::tuple <Args...>>;
                using last = std::tuple_element_t <count - 1, std::tuple <Args...>>;
                static_assert(is_symbol_v <first> || is_symbol_v <last>,
                              "nk::button: a symbol goes first (left of the text) or last (right of the text)");
                return is_symbol_v <first> ? symbol_position::first : symbol_position::last;
            }
        }

        /// The text of the arguments [Offset, Offset + sizeof...(I))
        template<std::size_t Offset, typename Tuple, std::size_t... I>
        [[nodiscard]] std::string_view text_slice(const Tuple& args, std::index_sequence <I...>) {
            return to_text(std::get <Offset + I>(args)...);
        }

        [[nodiscard]] inline bool trigger_on_release_build() noexcept {
#ifdef NK_BUTTON_TRIGGER_ON_RELEASE
            return true;
#else
            return false;
#endif
        }

        /**
         * @brief Runs one Nuklear button call with the behavior the options ask for, and reads its state.
         *
         * Press-triggered buttons in a release build use Nuklear's repeater behavior (true while held after a
         * press inside) and keep only the frame of the press.
         */
        template<typename Call>
        [[nodiscard]] button_result run_button(context_ref ctx, const button_options& options, Call&& call) {
            DEBUG_ENFORCE(current_panel(ctx) != nullptr && "nk::button must be used inside a window or group");
            DEBUG_ENFORCE(!(options.repeat && options.trigger != trigger::configured) &&
                "nk::button: repeat fires every frame while held; it can't be combined with a trigger");
            DEBUG_ENFORCE(!(options.trigger == trigger::release && !trigger_on_release_build()) &&
                "nk::button: trigger::release needs the NUKLEARPP_BUTTON_TRIGGER_ON_RELEASE build setting");

            nk_context* native = ctx.native();
            // The hover area: the widget's bounds widened by the touch padding, as Nuklear's button does
            const struct nk_vec2 touch = native->style.button.touch_padding;
            const struct nk_rect cell = next_widget_bounds(ctx);
            const struct nk_rect hover_area = nk_rect(cell.x - touch.x, cell.y - touch.y,
                                                      cell.w + 2 * touch.x, cell.h + 2 * touch.y);
            const bool takes_input = !native->current->widgets_disabled &&
                                     (native->current->layout->flags & NK_WINDOW_ROM) == 0;
            const bool press_from_repeater = options.trigger == trigger::press && trigger_on_release_build();
            const nk_button_behavior behavior =
                (options.repeat || press_from_repeater) ? NK_BUTTON_REPEATER : NK_BUTTON_DEFAULT;

            // A clipped button returns before Nuklear writes its state; start from "nothing happened"
            native->last_widget_state = 0;
            bool fired;
            {
                style_override saved_behavior(native->button_behavior, behavior);
                fired = std::forward <Call>(call)(native) != 0;
            }
            if (press_from_repeater) {
                fired = fired && nk_input_is_mouse_pressed(&native->input, NK_BUTTON_LEFT);
            }

            const nk_flags state = native->last_widget_state;
            const bool visible = state != 0;
            // Nuklear sets LEFT while the mouse stays over the button, and never when it moves off (the widget is
            // read-only once the mouse isn't over it), so "left" comes from the mouse positions instead
            const bool left = visible && takes_input &&
                              nk_input_is_mouse_prev_hovering_rect(&native->input, hover_area) &&
                              !nk_input_is_mouse_hovering_rect(&native->input, hover_area);
            return button_result{
                fired,
                (state & NK_WIDGET_STATE_HOVER) != 0,
                (state & NK_WIDGET_STATE_ACTIVED) != 0,
                (state & NK_WIDGET_STATE_ENTERED) != 0,
                left
            };
        }

        template<typename... Args>
        [[nodiscard]] button_result button(context_ref ctx, const button_options& options, const Args&... args) {
            constexpr symbol_position position = find_symbol <Args...>();
            const auto all = std::forward_as_tuple(args...);
            constexpr std::size_t count = sizeof...(Args);

            if constexpr (position == symbol_position::none) {
                const std::string_view text = to_text(args...);
                return run_button(ctx, options, [&](nk_context* c) {
                    if (options.align.empty()) {
                        return nk_button_text(c, text_data(text), text_length(text));
                    }
                    style_override alignment(c->style.button.text_alignment, resolve_align(options.align));
                    return nk_button_text(c, text_data(text), text_length(text));
                });
            } else {
                DEBUG_ENFORCE(options.align.empty() &&
                    "nk::button: symbol buttons center their text; the symbol's side comes from the argument order");
                const auto sym = static_cast <nk_symbol_type>(std::get <position == symbol_position::first ? 0 : count - 1>(all));
                if constexpr (count == 1) {
                    return run_button(ctx, options, [&](nk_context* c) { return nk_button_symbol(c, sym); });
                } else {
                    constexpr std::size_t offset = position == symbol_position::first ? 1 : 0;
                    const std::string_view text = text_slice <offset>(all, std::make_index_sequence <count - 1>{});
                    // Nuklear's alignment only picks the symbol's side: "left" puts the symbol on the right
                    const nk_flags side = position == symbol_position::first ? NK_TEXT_RIGHT : NK_TEXT_LEFT;
                    return run_button(ctx, options, [&](nk_context* c) {
                        return nk_button_symbol_text(c, sym, text_data(text), text_length(text), side);
                    });
                }
            }
        }
    }

    /**
     * @brief A push button in the next cell of the row.
     *
     * @code
     * if (nk::button(ctx, "OK")) { ... }
     * if (nk::button(ctx, "Delete ", count, " items")) { ... }      // joined like nk::label
     * if (nk::button(ctx, nk::symbol::plus, "Add")) { ... }         // symbol left of the text
     * if (nk::button(ctx, "Next ", nk::symbol::triangle_right)) { } // symbol right of the text
     * if (nk::button(ctx, nk::symbol::x)) { ... }                   // symbol only
     * if (nk::button(ctx, {.repeat = true}, nk::symbol::plus)) ++value;
     * @endcode
     *
     * Text arguments are joined as in nk::label. A symbol goes first or last; `align` applies to text-only
     * buttons. Fires on release by default (see nk::trigger); the result also reports hover and press state.
     */
    template<typename... Args>
        requires (sizeof...(Args) > 0)
    [[nodiscard]] button_result button(context_ref ctx, const button_options& options, const Args&... args) {
        return detail::button(ctx, options, args...);
    }

    /// nk::button with the default options
    template<typename First, typename... Rest>
        requires (!std::same_as <std::remove_cvref_t <First>, button_options>)
    [[nodiscard]] button_result button(context_ref ctx, const First& first, const Rest&... rest) {
        return detail::button(ctx, button_options{}, first, rest...);
    }

    /// A button filled with `color` (any color type), e.g. a swatch that opens a color picker
    template<detail::color_like Color>
    [[nodiscard]] button_result color_button(context_ref ctx, const button_options& options, const Color& color) {
        DEBUG_ENFORCE(options.align.empty() && "nk::color_button: a color button has no text to align");
        const struct nk_color c = detail::to_nk_color(color);
        return detail::run_button(ctx, options, [c](nk_context* native) { return nk_button_color(native, c); });
    }

    /// nk::color_button with the default options
    template<detail::color_like Color>
    [[nodiscard]] button_result color_button(context_ref ctx, const Color& color) {
        return color_button(ctx, button_options{}, color);
    }
}
