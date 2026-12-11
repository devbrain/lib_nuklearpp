//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file button.hh
 * @brief Push buttons: text, symbol and image buttons, color swatches, and the result they report.
 *
 * nkx::button() places one button in the next cell of the current row. Its arguments are text pieces (joined as
 * in nkx::label) and at most one icon, an nkx::symbol or an image (anything nkx::image_ref takes), first (left of
 * the text) or last (right of it). Optional leading arguments choose the behavior: an nkx::button_options, an
 * nkx::trigger, or an alignment.
 * The returned nkx::button_result tests true on the frame the button fires and also reports hover and press state.
 *
 * @code
 * nkx_row(ctx, 30, nkx::px(80), nkx::px(80)) {
 *     if (nkx::button(ctx, "OK")) { accept(); }
 *     if (nkx::button(ctx, nkx::symbol::x, "Cancel")) { reject(); }
 * }
 * @endcode
 */

#include <concepts>
#include <cstddef>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include <failsafe/enforce.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/image_ref.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/color.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/widget.hh>

namespace nkx {
    /// The symbols Nuklear draws on buttons and other icon-and-text widgets.
    enum class symbol {
        x                      = NK_SYMBOL_X, ///< An X (a cross).
        underscore             = NK_SYMBOL_UNDERSCORE, ///< An underscore (a short horizontal line at the bottom).
        circle_solid           = NK_SYMBOL_CIRCLE_SOLID, ///< A filled circle.
        circle_outline         = NK_SYMBOL_CIRCLE_OUTLINE, ///< A circle outline.
        rect_solid             = NK_SYMBOL_RECT_SOLID, ///< A filled rectangle.
        rect_outline           = NK_SYMBOL_RECT_OUTLINE, ///< A rectangle outline.
        triangle_up            = NK_SYMBOL_TRIANGLE_UP, ///< A filled triangle pointing up.
        triangle_down          = NK_SYMBOL_TRIANGLE_DOWN, ///< A filled triangle pointing down.
        triangle_left          = NK_SYMBOL_TRIANGLE_LEFT, ///< A filled triangle pointing left.
        triangle_right         = NK_SYMBOL_TRIANGLE_RIGHT, ///< A filled triangle pointing right.
        plus                   = NK_SYMBOL_PLUS, ///< A plus sign.
        minus                  = NK_SYMBOL_MINUS, ///< A minus sign.
        triangle_up_outline    = NK_SYMBOL_TRIANGLE_UP_OUTLINE, ///< A triangle outline pointing up.
        triangle_down_outline  = NK_SYMBOL_TRIANGLE_DOWN_OUTLINE, ///< A triangle outline pointing down.
        triangle_left_outline  = NK_SYMBOL_TRIANGLE_LEFT_OUTLINE, ///< A triangle outline pointing left.
        triangle_right_outline = NK_SYMBOL_TRIANGLE_RIGHT_OUTLINE ///< A triangle outline pointing right.
    };

    /**
     * @brief When a button fires.
     *
     * The build option NUKLEARPP_BUTTON_TRIGGER_ON_RELEASE (ON by default) decides whether Nuklear's buttons fire
     * on release; trigger::press gets press behavior in either build, trigger::release needs the option ON.
     */
    enum class trigger {
        configured, ///< The build's setting: on release, unless built with NUKLEARPP_BUTTON_TRIGGER_ON_RELEASE=OFF.
        press,      ///< On the frame the left mouse button goes down over the button.
        release     ///< When the left mouse button is released over the button after a press that started over it.
                    ///< Needs the default build setting (NUKLEARPP_BUTTON_TRIGGER_ON_RELEASE=ON).
    };

    /// Options of nkx::button and nkx::color_button: `nkx::button(ctx, {.repeat = true}, nkx::symbol::plus)`.
    struct button_options {
        /// Text alignment, for text-only buttons; empty (the default) keeps the style's alignment (centered).
        flags <nkx::align> align{};
        /// Fire on every frame while the button is held, so the rate follows the frame rate. Can't be combined
        /// with a trigger other than trigger::configured.
        bool repeat = false;
        /// When the button fires; see nkx::trigger.
        nkx::trigger trigger = nkx::trigger::configured;
    };

    /**
     * @brief What happened to a button this frame. Tests as `clicked`: `if (nkx::button(ctx, "OK")) { ... }`.
     *
     * A button scrolled out of view reports nothing (all flags false); a disabled or read-only one never fires and
     * reports no hover state. Outside a window everything is false and `bounds` is empty.
     */
    struct button_result {
        bool clicked = false; ///< The button fired this frame (see nkx::trigger and button_options::repeat).
        bool hovered = false; ///< The mouse is over the button.
        bool active = false;  ///< The left mouse button went down over the button and is still held.
        bool entered = false; ///< The mouse moved onto the button this frame.
        bool exited = false;    ///< The mouse moved off the button this frame.
        /// The button's cell in screen coordinates, e.g. to anchor a context menu; also set when the button is
        /// scrolled out of view.
        nkx::rect bounds{};

        /// Returns `clicked`.
        [[nodiscard]] constexpr explicit operator bool() const noexcept {
            return clicked;
        }
    };

    namespace detail {
        /// True for nkx::symbol.
        template<typename T>
        inline constexpr bool is_symbol_v = std::same_as <std::remove_cvref_t <T>, symbol>;

        /// True for an image: an nk_image, an nkx::image_ref, or a type with a to_nk_image() (see image_ref.hh). A
        /// type that is text too is text, as in labels and format_text (detail/format.hh).
        template<typename T>
        inline constexpr bool is_image_v = image_like <std::remove_cvref_t <T>> && !text_like <std::remove_cvref_t <T>>;

        /// An icon: a symbol or an image, drawn next to the text of buttons, selectables, menus and dropdowns.
        template<typename T>
        inline constexpr bool is_icon_v = is_symbol_v <T> || is_image_v <T>;

        /// Where an icon sits among a widget's arguments: first (left of the text), last (right of it), none.
        enum class icon_position {
            none,  ///< No icon.
            first, ///< The first argument, drawn left of the text.
            last   ///< The last argument, drawn right of the text.
        };

        /// Finds the icon among the arguments; more than one icon, or one in the middle, doesn't compile.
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

        /// The index of the icon among the arguments (Position must not be none).
        template<icon_position Position, std::size_t Count>
        inline constexpr std::size_t icon_index = Position == icon_position::first ? 0 : Count - 1;

        /// The index of the first text argument next to the icon.
        template<icon_position Position>
        inline constexpr std::size_t text_offset = Position == icon_position::first ? 1 : 0;

        /// Nuklear's alignment for an icon-and-text widget only picks the icon's side: "left" puts it on the right.
        [[nodiscard]] constexpr nk_flags icon_side(icon_position position) noexcept {
            return position == icon_position::first ? NK_TEXT_RIGHT : NK_TEXT_LEFT;
        }

        /// The text of the arguments [Offset, Offset + sizeof...(I)).
        template<std::size_t Offset, typename Tuple, std::size_t... I>
        [[nodiscard]] std::string_view text_slice(const Tuple& args, std::index_sequence <I...>) {
            return to_text(std::get <Offset + I>(args)...);
        }

        /// True if the library was built with buttons firing on release (NK_BUTTON_TRIGGER_ON_RELEASE).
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

        /// The implementation of nkx::button: picks the Nuklear call from the icon's presence and position.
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
                            return nk_button_image(c, image_ref(icon));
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
                            return nk_button_image_text(c, image_ref(icon), text_data(text), text_length(text),
                                                        side);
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
     * if (nkx::button(ctx, icons.image(), "Open")) { ... }           // an image works as a symbol does
     * if (nkx::button(ctx, {.repeat = true}, nkx::symbol::plus)) ++value;
     * @endcode
     *
     * Text arguments are joined as in nkx::label. An icon (symbol or image) goes first or last; more than one icon,
     * or an icon between text arguments, doesn't compile. `align` applies to text-only buttons. The button fires on
     * release by default (see nkx::trigger); the result also reports hover and press state.
     *
     * @param ctx The context.
     * @param options Alignment, repeat and trigger; see nkx::button_options.
     * @param args The label: text pieces and at most one icon (nkx::symbol or an image), at least one argument.
     * @return The button's state this frame; tests true when it fired.
     * @pre Inside a window or group. Checked by DEBUG_ENFORCE; in release builds nothing is placed and the result
     *      is empty.
     * @pre `options.repeat` is not combined with a trigger other than trigger::configured, trigger::release is used
     *      only in a build with NUKLEARPP_BUTTON_TRIGGER_ON_RELEASE=ON, and `options.align` is empty for a button
     *      with an icon. Checked by DEBUG_ENFORCE; in release builds `repeat` wins over the trigger,
     *      trigger::release fires on press, and the alignment is ignored.
     */
    template<typename... Args>
        requires (sizeof...(Args) > 0)
    [[nodiscard]] button_result button(context_ref ctx, const button_options& options, const Args&... args) {
        return detail::button(ctx, options, args...);
    }

    /**
     * @brief As above, with the default options: `nkx::button(ctx, "OK")`.
     * @param ctx The context.
     * @param first The first piece of the label (text or an icon).
     * @param rest The rest of the label.
     * @return The button's state this frame; tests true when it fired.
     */
    template<typename First, typename... Rest>
        requires (!std::same_as <std::remove_cvref_t <First>, button_options>) &&
                 (!std::same_as <std::remove_cvref_t <First>, nkx::trigger>) && (!detail::alignment_like <First>)
    [[nodiscard]] button_result button(context_ref ctx, const First& first, const Rest&... rest) {
        return detail::button(ctx, button_options{}, first, rest...);
    }

    /**
     * @brief As above, with only a trigger: `nkx::button(ctx, nkx::trigger::press, "Fire")`.
     * @param ctx The context.
     * @param when When the button fires.
     * @param args The label: text pieces and at most one icon.
     * @return The button's state this frame; tests true when it fired.
     */
    template<std::same_as <nkx::trigger> Trigger, typename... Args>
        requires (sizeof...(Args) > 0)
    [[nodiscard]] button_result button(context_ref ctx, Trigger when, const Args&... args) {
        return detail::button(ctx, button_options{.trigger = when}, args...);
    }

    /**
     * @brief As above, with only a text alignment (text-only buttons): `nkx::button(ctx, nkx::align::left, "Details")`.
     * @param ctx The context.
     * @param align The text alignment.
     * @param args The label: text pieces only.
     * @return The button's state this frame; tests true when it fired.
     */
    template<detail::alignment_like Alignment, typename... Args>
        requires (sizeof...(Args) > 0)
    [[nodiscard]] button_result button(context_ref ctx, const Alignment& align, const Args&... args) {
        return detail::button(ctx, button_options{.align = align}, args...);
    }

    /**
     * @brief A button filled with a color and no text, e.g. a swatch that opens a color picker.
     * @param ctx The context.
     * @param options Repeat and trigger; `align` must be empty (a color button has no text).
     * @param color The fill color, of any color type.
     * @return The button's state this frame; tests true when it fired.
     * @pre As for nkx::button. A non-empty `align` is caught by DEBUG_ENFORCE and ignored in release builds.
     */
    template<detail::color_like Color>
    [[nodiscard]] button_result color_button(context_ref ctx, const button_options& options, const Color& color) {
        DEBUG_ENFORCE(options.align.empty() && "nkx::color_button: a color button has no text to align");
        const struct nk_color c = detail::to_nk_color(color);
        return detail::run_button(ctx, options, [c](nk_context* native) { return nk_button_color(native, c); });
    }

    /**
     * @brief As above, with the default options.
     * @param ctx The context.
     * @param color The fill color, of any color type.
     * @return The button's state this frame; tests true when it fired.
     */
    template<detail::color_like Color>
    [[nodiscard]] button_result color_button(context_ref ctx, const Color& color) {
        return color_button(ctx, button_options{}, color);
    }
}
