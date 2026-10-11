//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file input.hh
 * @brief Reading this frame's input: mouse, keys and typed text, whether the UI wants them, and clicks on widgets.
 *
 * nkx::input() gives a cheap read-only view of the input the backend fed to Nuklear for this frame. nkx::wants_mouse
 * and nkx::wants_keyboard tell an application whether to keep the mouse and the keys from its own scene.
 * nkx::clicked reports right, middle and double clicks on a widget, which Nuklear's widgets don't report themselves.
 *
 * @code
 * const auto in = nkx::input(ctx);
 * if (in.key_pressed(nkx::input_key::enter)) { submit(); }
 *
 * const auto row = nkx::selectable(ctx, selected, name);
 * if (nkx::clicked(ctx, row, nkx::mouse_button::right)) { show_menu_for(name); }
 * @endcode
 *
 * The helpers nkx::text_edit_mods and nkx::text_shortcut hold the rules a backend uses to map keys to text-field
 * editing; the toolkit uses the same rules to decide which keys a focused text field keeps.
 */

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
    /// The mouse buttons Nuklear tracks.
    enum class mouse_button {
        left = NK_BUTTON_LEFT,           ///< The left (primary) button.
        middle = NK_BUTTON_MIDDLE,       ///< The middle button (usually the wheel).
        right = NK_BUTTON_RIGHT,         ///< The right (secondary) button.
        double_click = NK_BUTTON_DOUBLE, ///< A second click of the left button, close enough in time to the first.
        x1 = NK_BUTTON_X1,               ///< Mouse button 4, usually "back".
        x2 = NK_BUTTON_X2                ///< Mouse button 5, usually "forward".
    };

    /// The number of nkx::mouse_button values.
    inline constexpr std::size_t mouse_button_count = NK_BUTTON_MAX;

    /**
     * @brief Nuklear's keys (its nk_keys values): physical keys, and the commands a backend maps for text fields and
     * scrolling.
     *
     * Most text commands are produced by the backend from key combinations (Ctrl+C gives copy, Home gives text_start
     * and scroll_start); nkx::text_shortcut lists the Ctrl+letter ones. The keys named in parentheses below are the
     * ones the sdlpp backend maps.
     */
    enum class input_key {
        shift = NK_KEY_SHIFT,                         ///< Either Shift key.
        ctrl = NK_KEY_CTRL,                           ///< Either Ctrl key.
        del = NK_KEY_DEL,                             ///< Delete.
        enter = NK_KEY_ENTER,                         ///< Enter or keypad Enter.
        tab = NK_KEY_TAB,                             ///< Tab.
        backspace = NK_KEY_BACKSPACE,                 ///< Backspace.
        copy = NK_KEY_COPY,                           ///< Copy the selection (Ctrl+C).
        cut = NK_KEY_CUT,                             ///< Cut the selection (Ctrl+X).
        paste = NK_KEY_PASTE,                         ///< Paste (Ctrl+V).
        up = NK_KEY_UP,                               ///< Up arrow.
        down = NK_KEY_DOWN,                           ///< Down arrow.
        left = NK_KEY_LEFT,                           ///< Left arrow.
        right = NK_KEY_RIGHT,                         ///< Right arrow.
        text_insert_mode = NK_KEY_TEXT_INSERT_MODE,   ///< Switch a text field to insert mode (Insert, toggling).
        text_replace_mode = NK_KEY_TEXT_REPLACE_MODE, ///< Switch a text field to replace mode (Insert, toggling).
        text_reset_mode = NK_KEY_TEXT_RESET_MODE,     ///< Leave a text field's insert or replace mode (Escape).
        text_line_start = NK_KEY_TEXT_LINE_START,     ///< Move to the start of the line (Ctrl+B).
        text_line_end = NK_KEY_TEXT_LINE_END,         ///< Move to the end of the line (Ctrl+E).
        text_start = NK_KEY_TEXT_START,               ///< Move to the start of the text (Home).
        text_end = NK_KEY_TEXT_END,                   ///< Move to the end of the text (End).
        text_undo = NK_KEY_TEXT_UNDO,                 ///< Undo (Ctrl+Z).
        text_redo = NK_KEY_TEXT_REDO,                 ///< Redo (Ctrl+Y, or Nuklear's Ctrl+R).
        text_select_all = NK_KEY_TEXT_SELECT_ALL,     ///< Select all (Ctrl+A).
        text_word_left = NK_KEY_TEXT_WORD_LEFT,       ///< Move one word left (Ctrl+Left).
        text_word_right = NK_KEY_TEXT_WORD_RIGHT,     ///< Move one word right (Ctrl+Right).
        scroll_start = NK_KEY_SCROLL_START,           ///< Scroll to the top (Home).
        scroll_end = NK_KEY_SCROLL_END,               ///< Scroll to the bottom (End).
        scroll_down = NK_KEY_SCROLL_DOWN,             ///< Scroll down a page (Page Down).
        scroll_up = NK_KEY_SCROLL_UP                  ///< Scroll up a page (Page Up).
    };

    /**
     * @brief Returns whether text fields get their editing keys with the given modifiers held.
     *
     * Not with Alt held: keys with Alt belong to the application (menus, accelerators), and AltGr arrives as
     * Ctrl+Alt. Shift and Ctrl still edit (selecting, moving by words). Backends use this rule when they map keys,
     * and the toolkit uses it to decide which keys a focused text field keeps from shortcuts.
     *
     * @param alt True if Alt is held.
     */
    [[nodiscard]] constexpr bool text_edit_mods(bool alt) noexcept {
        return !alt;
    }

    /**
     * @brief Returns the text-field command a backend maps to Ctrl+`letter`, with or without Shift.
     *
     * The table: A select all, C copy, X cut, V paste, Z undo, Y or R redo, B line start and E line end (as in
     * Emacs).
     * Backends use it when they map keys, and the toolkit uses it to decide which keys a focused text field keeps
     * from shortcuts.
     *
     * @param letter The letter, in upper case.
     * @return The command, or std::nullopt if Ctrl+`letter` isn't a text-field shortcut.
     */
    [[nodiscard]] constexpr std::optional<input_key> text_shortcut(char32_t letter) noexcept {
        switch (letter) {
            case U'A': return input_key::text_select_all;
            case U'C': return input_key::copy;
            case U'X': return input_key::cut;
            case U'V': return input_key::paste;
            case U'Z': return input_key::text_undo;
            case U'Y': // (Windows' redo)
            case U'R': return input_key::text_redo;
            case U'B': return input_key::text_line_start;
            case U'E': return input_key::text_line_end;
            default: return std::nullopt;
        }
    }

    /**
     * @brief This frame's input as Nuklear received it from the backend: `const auto in = nkx::input(ctx);`.
     *
     * A cheap view of the context's input. It points into the context, so it must not outlive it, and its answers
     * are meaningful between nk_input_end and the next nk_input_begin, that is while the UI is built. "Pressed" and
     * "released" mean the button or key changed this frame. Positions are in screen coordinates.
     */
    class input_view {
        public:
            /// Views the input of `ctx`.
            explicit input_view(context_ref ctx) noexcept
                : m_in(&ctx.native()->input) {
            }

            /// Returns the mouse position.
            [[nodiscard]] nkx::point mouse_position() const noexcept { return m_in->mouse.pos; }
            /// Returns how far the mouse moved since the last frame.
            [[nodiscard]] nkx::point mouse_delta() const noexcept { return m_in->mouse.delta; }
            /// Returns the wheel movement this frame (y: up is positive; x: horizontal wheels and tilt).
            [[nodiscard]] nkx::point wheel() const noexcept { return m_in->mouse.scroll_delta; }

            /// Returns true if `button` is held down.
            [[nodiscard]] bool mouse_down(mouse_button button) const noexcept {
                return nk_input_is_mouse_down(m_in, native(button)) != 0;
            }
            /// Returns true if `button` went down this frame, even if it also came back up (a tap shorter than a
            /// frame, which Nuklear's nk_input_is_mouse_pressed misses).
            [[nodiscard]] bool mouse_pressed(mouse_button button) const noexcept {
                const struct nk_mouse_button& b = m_in->mouse.buttons[native(button)];
                return b.clicked != 0 && (b.down || b.clicked >= 2);
            }
            /// Returns true if `button` came up this frame, even if it also went back down.
            [[nodiscard]] bool mouse_released(mouse_button button) const noexcept {
                const struct nk_mouse_button& b = m_in->mouse.buttons[native(button)];
                return b.clicked != 0 && (!b.down || b.clicked >= 2);
            }

            /// Returns true if the mouse is inside `rect` (screen coordinates), whatever is drawn there.
            [[nodiscard]] bool hovering(nkx::rect rect) const noexcept {
                return nk_input_is_mouse_hovering_rect(m_in, rect) != 0;
            }

            /// Returns true if the mouse was inside `rect` last frame (e.g. to keep hold of a splitter dragged faster
            /// than it follows).
            [[nodiscard]] bool was_hovering(nkx::rect rect) const noexcept {
                return nk_input_is_mouse_prev_hovering_rect(m_in, rect) != 0;
            }

            /// Returns true if the key `k` is held down.
            [[nodiscard]] bool key_down(input_key k) const noexcept {
                return nk_input_is_key_down(m_in, static_cast <nk_keys>(k)) != 0;
            }
            /// Returns true if the key `k` went down this frame.
            [[nodiscard]] bool key_pressed(input_key k) const noexcept {
                return nk_input_is_key_pressed(m_in, static_cast <nk_keys>(k)) != 0;
            }
            /// Returns true if the key `k` came up this frame.
            [[nodiscard]] bool key_released(input_key k) const noexcept {
                return nk_input_is_key_released(m_in, static_cast <nk_keys>(k)) != 0;
            }

            /// Returns the text typed this frame, in UTF-8 (at most NK_INPUT_MAX bytes). The view points into the
            /// context and changes with the next frame's input.
            [[nodiscard]] std::string_view text() const noexcept {
                return {m_in->keyboard.text, static_cast <std::size_t>(m_in->keyboard.text_len)};
            }

            /// Returns Nuklear's input struct, for what the view doesn't cover.
            [[nodiscard]] const struct nk_input& native() const noexcept { return *m_in; }

        private:
            [[nodiscard]] static constexpr nk_buttons native(mouse_button button) noexcept {
                return static_cast <nk_buttons>(button);
            }

            const struct nk_input* m_in;
    };

    /// Returns a view of this frame's input (see nkx::input_view).
    [[nodiscard]] inline input_view input(context_ref ctx) noexcept {
        return input_view(ctx);
    }

    /**
     * @brief Returns true if the UI uses the mouse: it is over a window, or a widget is being held (e.g. a slider
     * dragged out of its window).
     *
     * Ask after building the frame's UI, and keep the mouse from your own scene while it is true.
     * @see wants_keyboard
     */
    [[nodiscard]] inline bool wants_mouse(context_ref ctx) {
        return nk_window_is_any_hovered(ctx.native()) != 0 || nk_item_is_any_active(ctx.native()) != 0;
    }

    /// Returns the seconds since the last frame, as the backend set them (Nuklear's delta_time_seconds); for
    /// animations.
    [[nodiscard]] inline float delta_time(context_ref ctx) noexcept {
        return ctx.native()->delta_time_seconds;
    }

    /**
     * @brief Returns true if the UI uses the keyboard: a text field, or a property being typed into, is active in
     * the focused window or in its open popup.
     *
     * Keep keys from your own scene while it is true.
     * @see wants_mouse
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
        /// Widget results (button_result, widget_result, display_result, ...) report their cell as `bounds`.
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
     * @brief Returns true if a click with `button` completed in `bounds` this frame, in the current window or group.
     *
     * Meant for the right button, the middle button or a double click on a widget, whose result gives its bounds.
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
     *
     * @param ctx    The context.
     * @param bounds The widget's cell, in screen coordinates.
     * @param button The button; the left button by default.
     * @pre Called inside a window or group: a debug build traps otherwise; a release build returns false.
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

    /**
     * @brief As above, for a widget's result: tests the click in its `bounds`.
     * @param ctx    The context.
     * @param widget A widget's result (anything with a `bounds` field that isn't itself a rectangle).
     * @param button The button; the left button by default.
     */
    template<detail::has_bounds Result>
        requires (!detail::rect_like <Result>)
    [[nodiscard]] bool clicked(context_ref ctx, const Result& widget, mouse_button button = mouse_button::left) {
        return clicked(ctx, widget.bounds, button);
    }
}
