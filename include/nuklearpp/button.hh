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
#include <nuklearpp/geometry.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/color.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/widget.hh>

namespace nkx {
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

    /// Options of nkx::button: `nkx::button(ctx, {.repeat = true}, nkx::symbol::plus)`
    struct button_options {
        flags <nkx::align> align{};               ///< text-only buttons; default: the style's (centered)
        bool repeat = false;                     ///< fire every frame while held (rate follows the frame rate)
        nkx::trigger trigger = nkx::trigger::configured;
    };

    /**
     * @brief What happened to a button this frame. Tests as `clicked`: `if (nkx::button(ctx, "OK")) { ... }`.
     *
     * A button scrolled out of view reports nothing (all false); a disabled or read-only one never fires and
     * reports no hover state.
     */
    struct button_result {
        bool clicked = false; ///< fired this frame
        bool hovered = false; ///< the mouse is over it
        bool active = false;  ///< held down
        bool entered = false; ///< the mouse moved onto it this frame
        bool exited = false;    ///< the mouse moved off it this frame
        nkx::rect bounds{}; ///< the button's cell, e.g. to anchor a context menu (also set when clipped)

        [[nodiscard]] constexpr explicit operator bool() const noexcept {
            return clicked;
        }
    };

    namespace detail {
        template<typename T>
        inline constexpr bool is_symbol_v = std::same_as <std::remove_cvref_t <T>, symbol>;

        template<typename T>
        inline constexpr bool is_image_v = std::same_as <std::remove_cvref_t <T>, struct nk_image>;

        /// An icon: a symbol or an image, drawn next to the text of buttons, selectables, menus and dropdowns
        template<typename T>
        inline constexpr bool is_icon_v = is_symbol_v <T> || is_image_v <T>;

        /// Where an icon sits among a widget's arguments: first (left of the text), last (right of it), none
        enum class icon_position {
            none,
            first,
            last
        };

        template<typename... Args>
        [[nodiscard]] consteval icon_position find_icon() {
            constexpr std::size_t count = sizeof...(Args);
            constexpr std::size_t icons = (std::size_t{0} + ... + (is_icon_v <Args> ? 1u : 0u));
            static_assert(icons <= 1, "nk: at most one icon (symbol or image) per widget");
            if constexpr (icons == 0) {
                return icon_position::none;
            } else {
                using first = std::tuple_element_t <0, std::tuple <Args...>>;
                using last = std::tuple_element_t <count - 1, std::tuple <Args...>>;
                static_assert(is_icon_v <first> || is_icon_v <last>,
                              "nk: an icon (symbol or image) goes first (left of the text) or last (right of it)");
                return is_icon_v <first> ? icon_position::first : icon_position::last;
            }
        }

        /// The index of the icon among the arguments (Position must not be none)
        template<icon_position Position, std::size_t Count>
        inline constexpr std::size_t icon_index = Position == icon_position::first ? 0 : Count - 1;

        /// The index of the first text argument next to the icon
        template<icon_position Position>
        inline constexpr std::size_t text_offset = Position == icon_position::first ? 1 : 0;

        /// Nuklear's alignment for an icon-and-text widget only picks the icon's side: "left" puts it on the right
        [[nodiscard]] constexpr nk_flags icon_side(icon_position position) noexcept {
            return position == icon_position::first ? NK_TEXT_RIGHT : NK_TEXT_LEFT;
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
            DEBUG_ENFORCE(current_panel(ctx) != nullptr && "nkx::button must be used inside a window or group");
            DEBUG_ENFORCE(!(options.repeat && options.trigger != trigger::configured) &&
                "nkx::button: repeat fires every frame while held; it can't be combined with a trigger");
            DEBUG_ENFORCE(!(options.trigger == trigger::release && !trigger_on_release_build()) &&
                "nkx::button: trigger::release needs the NUKLEARPP_BUTTON_TRIGGER_ON_RELEASE build setting");

            nk_context* native = ctx.native();
            const bool press_from_repeater = options.trigger == trigger::press && trigger_on_release_build();
            const nk_button_behavior behavior =
                (options.repeat || press_from_repeater) ? NK_BUTTON_REPEATER : NK_BUTTON_DEFAULT;

            const auto [fired, state] = observe_widget(ctx, native->style.button.touch_padding, [&](nk_context* c) {
                style_override saved_behavior(c->button_behavior, behavior);
                return std::forward <Call>(call)(c) != 0;
            });
            const bool clicked = press_from_repeater
                                     ? fired && nk_input_is_mouse_pressed(&native->input, NK_BUTTON_LEFT)
                                     : fired;
            return button_result{clicked, state.hovered, state.active, state.entered, state.exited, state.bounds};
        }

        template<typename... Args>
        [[nodiscard]] button_result button(context_ref ctx, const button_options& options, const Args&... args) {
            constexpr icon_position position = find_icon <Args...>();
            const auto all = std::forward_as_tuple(args...);
            constexpr std::size_t count = sizeof...(Args);

            if constexpr (position == icon_position::none) {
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
                    "nkx::button: icon buttons center their text; the icon's side comes from the argument order");
                const auto& icon = std::get <icon_index <position, count>>(all);
                if constexpr (count == 1) {
                    return run_button(ctx, options, [&](nk_context* c) {
                        if constexpr (is_symbol_v <decltype(icon)>) {
                            return nk_button_symbol(c, static_cast <nk_symbol_type>(icon));
                        } else {
                            return nk_button_image(c, icon);
                        }
                    });
                } else {
                    const std::string_view text =
                        text_slice <text_offset <position>>(all, std::make_index_sequence <count - 1>{});
                    const nk_flags side = icon_side(position);
                    return run_button(ctx, options, [&](nk_context* c) {
                        if constexpr (is_symbol_v <decltype(icon)>) {
                            return nk_button_symbol_text(c, static_cast <nk_symbol_type>(icon), text_data(text),
                                                         text_length(text), side);
                        } else {
                            return nk_button_image_text(c, icon, text_data(text), text_length(text), side);
                        }
                    });
                }
            }
        }
    }

    /**
     * @brief A push button in the next cell of the row.
     *
     * @code
     * if (nkx::button(ctx, "OK")) { ... }
     * if (nkx::button(ctx, "Delete ", count, " items")) { ... }      // joined like nkx::label
     * if (nkx::button(ctx, nkx::symbol::plus, "Add")) { ... }         // symbol left of the text
     * if (nkx::button(ctx, "Next ", nkx::symbol::triangle_right)) { } // symbol right of the text
     * if (nkx::button(ctx, nkx::symbol::x)) { ... }                   // symbol only
     * if (nkx::button(ctx, icons.image(), "Open")) { ... }           // an image (nk_image) works as a symbol does
     * if (nkx::button(ctx, {.repeat = true}, nkx::symbol::plus)) ++value;
     * @endcode
     *
     * Text arguments are joined as in nkx::label. An icon (symbol or image) goes first or last; `align` applies to text-only
     * buttons. Fires on release by default (see nkx::trigger); the result also reports hover and press state.
     */
    template<typename... Args>
        requires (sizeof...(Args) > 0)
    [[nodiscard]] button_result button(context_ref ctx, const button_options& options, const Args&... args) {
        return detail::button(ctx, options, args...);
    }

    /// nkx::button with the default options
    template<typename First, typename... Rest>
        requires (!std::same_as <std::remove_cvref_t <First>, button_options>) &&
                 (!std::same_as <std::remove_cvref_t <First>, nkx::trigger>) && (!detail::alignment_like <First>)
    [[nodiscard]] button_result button(context_ref ctx, const First& first, const Rest&... rest) {
        return detail::button(ctx, button_options{}, first, rest...);
    }

    /// nkx::button with only a trigger: `nkx::button(ctx, nkx::trigger::press, "Fire")`
    template<std::same_as <nkx::trigger> Trigger, typename... Args>
        requires (sizeof...(Args) > 0)
    [[nodiscard]] button_result button(context_ref ctx, Trigger when, const Args&... args) {
        return detail::button(ctx, button_options{.trigger = when}, args...);
    }

    /// nkx::button with only an alignment (text-only buttons): `nkx::button(ctx, nkx::align::left, "Details")`
    template<detail::alignment_like Alignment, typename... Args>
        requires (sizeof...(Args) > 0)
    [[nodiscard]] button_result button(context_ref ctx, const Alignment& align, const Args&... args) {
        return detail::button(ctx, button_options{.align = align}, args...);
    }

    /// A button filled with `color` (any color type), e.g. a swatch that opens a color picker
    template<detail::color_like Color>
    [[nodiscard]] button_result color_button(context_ref ctx, const button_options& options, const Color& color) {
        DEBUG_ENFORCE(options.align.empty() && "nkx::color_button: a color button has no text to align");
        const struct nk_color c = detail::to_nk_color(color);
        return detail::run_button(ctx, options, [c](nk_context* native) { return nk_button_color(native, c); });
    }

    /// nkx::color_button with the default options
    template<detail::color_like Color>
    [[nodiscard]] button_result color_button(context_ref ctx, const Color& color) {
        return color_button(ctx, button_options{}, color);
    }
}
