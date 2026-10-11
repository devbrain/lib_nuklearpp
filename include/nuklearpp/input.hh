//
// Created by igor on 04/10/2026.
//

#pragma once

#include <concepts>
#include <cstddef>
#include <optional>
#include <string_view>

#include <failsafe/enforce.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/widget.hh>

namespace nkx {
    /// The mouse buttons Nuklear tracks; double_click is a second click of the left button
    enum class mouse_button {
        left = NK_BUTTON_LEFT,
        middle = NK_BUTTON_MIDDLE,
        right = NK_BUTTON_RIGHT,
        double_click = NK_BUTTON_DOUBLE,
        x1 = NK_BUTTON_X1, ///< mouse button 4, usually "back"
        x2 = NK_BUTTON_X2  ///< mouse button 5, usually "forward"
    };

    inline constexpr std::size_t mouse_button_count = NK_BUTTON_MAX;

    /// Nuklear's keys (nk_keys): physical keys, and the shortcuts a backend maps for text fields and scrolling
    enum class input_key {
        shift = NK_KEY_SHIFT,
        ctrl = NK_KEY_CTRL,
        del = NK_KEY_DEL,
        enter = NK_KEY_ENTER,
        tab = NK_KEY_TAB,
        backspace = NK_KEY_BACKSPACE,
        copy = NK_KEY_COPY,
        cut = NK_KEY_CUT,
        paste = NK_KEY_PASTE,
        up = NK_KEY_UP,
        down = NK_KEY_DOWN,
        left = NK_KEY_LEFT,
        right = NK_KEY_RIGHT,
        text_insert_mode = NK_KEY_TEXT_INSERT_MODE,
        text_replace_mode = NK_KEY_TEXT_REPLACE_MODE,
        text_reset_mode = NK_KEY_TEXT_RESET_MODE,
        text_line_start = NK_KEY_TEXT_LINE_START,
        text_line_end = NK_KEY_TEXT_LINE_END,
        text_start = NK_KEY_TEXT_START,
        text_end = NK_KEY_TEXT_END,
        text_undo = NK_KEY_TEXT_UNDO,
        text_redo = NK_KEY_TEXT_REDO,
        text_select_all = NK_KEY_TEXT_SELECT_ALL,
        text_word_left = NK_KEY_TEXT_WORD_LEFT,
        text_word_right = NK_KEY_TEXT_WORD_RIGHT,
        scroll_start = NK_KEY_SCROLL_START,
        scroll_end = NK_KEY_SCROLL_END,
        scroll_down = NK_KEY_SCROLL_DOWN,
        scroll_up = NK_KEY_SCROLL_UP
    };

    /// Whether a backend gives text fields their editing keys with these modifiers: not with Alt held (Alt's keys are
    /// the application's, AltGr is Ctrl+Alt); Shift and Ctrl edit (selecting, by words). One rule for the backends and
    /// for the toolkit's rule that a focused field keeps its keys (docs/design/toolkit.md §28.10)
    [[nodiscard]] constexpr bool text_edit_mods(bool alt) noexcept {
        return !alt;
    }

    /// The text fields' Ctrl+letter shortcuts a backend maps (`letter` upper case), with or without Shift: select
    /// all, copy, cut, paste, undo, redo, line start and end (Emacs' Ctrl+B and Ctrl+E). nullopt: none. One table for
    /// the backends and for the toolkit's rule that a focused field keeps its keys (docs/design/toolkit.md §28.10)
    [[nodiscard]] constexpr std::optional<input_key> text_shortcut(char32_t letter) noexcept {
        switch (letter) {
            case U'A': return input_key::text_select_all;
            case U'C': return input_key::copy;
            case U'X': return input_key::cut;
            case U'V': return input_key::paste;
            case U'Z': return input_key::text_undo;
            case U'R': return input_key::text_redo;
            case U'B': return input_key::text_line_start;
            case U'E': return input_key::text_line_end;
            default: return std::nullopt;
        }
    }

    /**
     * @brief This frame's input as Nuklear received it from the backend: `const auto in = nkx::input(ctx);`
     *
     * A cheap view of the context's input, valid between nk_input_end and the next nk_input_begin (while the UI is
     * built). "pressed" and "released" mean the button or key changed this frame.
     */
    class input_view {
        public:
            explicit input_view(context_ref ctx) noexcept
                : m_in(&ctx.native()->input) {
            }

            [[nodiscard]] nkx::point mouse_position() const noexcept { return m_in->mouse.pos; }
            [[nodiscard]] nkx::point mouse_delta() const noexcept { return m_in->mouse.delta; }
            /// The wheel this frame (y: up is positive)
            [[nodiscard]] nkx::point wheel() const noexcept { return m_in->mouse.scroll_delta; }

            [[nodiscard]] bool mouse_down(mouse_button button) const noexcept {
                return nk_input_is_mouse_down(m_in, native(button)) != 0;
            }
            /// The button went down this frame, even if it also came back up (a tap shorter than a frame, which
            /// Nuklear's nk_input_is_mouse_pressed misses)
            [[nodiscard]] bool mouse_pressed(mouse_button button) const noexcept {
                const struct nk_mouse_button& b = m_in->mouse.buttons[native(button)];
                return b.clicked != 0 && (b.down || b.clicked >= 2);
            }
            /// The button came up this frame, even if it also went back down
            [[nodiscard]] bool mouse_released(mouse_button button) const noexcept {
                const struct nk_mouse_button& b = m_in->mouse.buttons[native(button)];
                return b.clicked != 0 && (!b.down || b.clicked >= 2);
            }

            /// The mouse is inside `rect` (screen coordinates), whatever is drawn there
            [[nodiscard]] bool hovering(nkx::rect rect) const noexcept {
                return nk_input_is_mouse_hovering_rect(m_in, rect) != 0;
            }

            /// The mouse was inside `rect` last frame (e.g. to keep hold of a splitter dragged faster than it moves)
            [[nodiscard]] bool was_hovering(nkx::rect rect) const noexcept {
                return nk_input_is_mouse_prev_hovering_rect(m_in, rect) != 0;
            }

            [[nodiscard]] bool key_down(input_key k) const noexcept {
                return nk_input_is_key_down(m_in, static_cast <nk_keys>(k)) != 0;
            }
            [[nodiscard]] bool key_pressed(input_key k) const noexcept {
                return nk_input_is_key_pressed(m_in, static_cast <nk_keys>(k)) != 0;
            }
            [[nodiscard]] bool key_released(input_key k) const noexcept {
                return nk_input_is_key_released(m_in, static_cast <nk_keys>(k)) != 0;
            }

            /// The text typed this frame, UTF-8 (at most NK_INPUT_MAX bytes)
            [[nodiscard]] std::string_view text() const noexcept {
                return {m_in->keyboard.text, static_cast <std::size_t>(m_in->keyboard.text_len)};
            }

            [[nodiscard]] const struct nk_input& native() const noexcept { return *m_in; }

        private:
            [[nodiscard]] static constexpr nk_buttons native(mouse_button button) noexcept {
                return static_cast <nk_buttons>(button);
            }

            const struct nk_input* m_in;
    };

    /// This frame's input (see nkx::input_view)
    [[nodiscard]] inline input_view input(context_ref ctx) noexcept {
        return input_view(ctx);
    }

    /**
     * @brief The UI uses the mouse: it is over a window, or a widget is being held (e.g. a slider dragged out of
     * its window). Ask after building the frame's UI, and keep the mouse from your scene while it is true.
     */
    [[nodiscard]] inline bool wants_mouse(context_ref ctx) {
        return nk_window_is_any_hovered(ctx.native()) != 0 || nk_item_is_any_active(ctx.native()) != 0;
    }

    /// The seconds since the last frame, as the backend set them (Nuklear's delta_time_seconds): for animations (§30.6)
    [[nodiscard]] inline float delta_time(context_ref ctx) noexcept {
        return ctx.native()->delta_time_seconds;
    }

    /**
     * @brief The UI uses the keyboard: a text field, or a property being typed into, has it (in the focused window
     * or its popup). Keep keys from your scene while it is true; see also nkx::wants_mouse.
     */
    [[nodiscard]] inline bool wants_keyboard(context_ref ctx) noexcept {
        constexpr int property_typing = 1; // NK_PROPERTY_EDIT, private to Nuklear's implementation
        const auto typing = [](const struct nk_window* w) {
            return w != nullptr && (w->flags & NK_WINDOW_HIDDEN) == 0 &&
                   (w->edit.active != 0 || (w->property.active != 0 && w->property.state == property_typing));
        };
        const struct nk_window* focused = ctx.native()->active;
        return focused != nullptr && (typing(focused) || (focused->popup.active && typing(focused->popup.win)));
    }

    namespace detail {
        /// Widget results (button_result, widget_result, display_result, ...) report their cell as `bounds`
        template<typename T>
        concept has_bounds = requires(const T& t) {
            { t.bounds } -> std::convertible_to <struct nk_rect>;
        };

        /**
         * A click with `button` completed in `cell` this frame. Nuklear remembers where a press started only for
         * the left button: for the others it keeps only where the button last changed, so they count a release (or
         * a press, in press-trigger builds) inside the cell, wherever the press was.
         */
        [[nodiscard]] inline bool button_fired(const nk_context* ctx, struct nk_rect cell, nk_buttons button) {
            if (button == NK_BUTTON_LEFT) {
                return click_fired(ctx, cell);
            }
            const struct nk_mouse_button& state = ctx->input.mouse.buttons[button];
#ifdef NK_BUTTON_TRIGGER_ON_RELEASE
            const bool fired = nk_input_is_mouse_released(&ctx->input, button);
#else
            const bool fired = nk_input_is_mouse_pressed(&ctx->input, button);
#endif
            return fired && NK_INBOX(state.clicked_pos.x, state.clicked_pos.y, cell.x, cell.y, cell.w, cell.h);
        }
    }

    /**
     * @brief A click with `button` completed in `bounds` this frame, in the current window or group: for the right
     * button, the middle button or a double click on a widget, whose result gives its bounds.
     *
     * @code
     * const auto row = nkx::selectable(ctx, selected, name);
     * if (nkx::clicked(ctx, row, nkx::mouse_button::right)) show_menu_for(name);
     * if (nkx::clicked(ctx, row, nkx::mouse_button::double_click)) open(name);
     * @endcode
     *
     * Clicks follow the button trigger, as buttons do (on release, or on press, per the build). A left click needs
     * the press inside too; for the other buttons Nuklear doesn't record where the press was, so a release inside
     * counts. Clicks don't count while the window takes no input (a popup is open over it, or widgets are
     * disabled), nor outside the visible part of the cell. Call it right after the widget, in the same window.
     */
    [[nodiscard]] inline bool clicked(context_ref ctx, nkx::rect bounds, mouse_button button = mouse_button::left) {
        DEBUG_ENFORCE(detail::current_panel(ctx) != nullptr && "nkx::clicked must be used inside a window or group");
        const nk_context* native = ctx.native();
        if (detail::current_panel(ctx) == nullptr || native->current->widgets_disabled ||
            (native->current->layout->flags & NK_WINDOW_ROM) != 0) {
            return false;
        }
        const struct nk_rect cell = bounds;
        const struct nk_rect clip = detail::current_panel(ctx)->clip;
        const struct nk_vec2 mouse = native->input.mouse.pos;
        return NK_INBOX(mouse.x, mouse.y, clip.x, clip.y, clip.w, clip.h) &&
               NK_INBOX(mouse.x, mouse.y, cell.x, cell.y, cell.w, cell.h) &&
               detail::button_fired(native, cell, static_cast <nk_buttons>(button));
    }

    /// nkx::clicked on a widget's result (its `bounds`)
    template<detail::has_bounds Result>
        requires (!detail::rect_like <Result>)
    [[nodiscard]] bool clicked(context_ref ctx, const Result& widget, mouse_button button = mouse_button::left) {
        return clicked(ctx, widget.bounds, button);
    }
}
