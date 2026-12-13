#pragma once

/**
 * @file sdlpp_input.hh
 * @brief Nuklear's input from SDL events, for a host that owns its nk_context: keys, mouse buttons, motion, the wheel,
 * text, and SDL's clipboard.
 *
 * nkx::sdlpp::context feeds its own context with these. A host that draws Nuklear's frame itself (a game engine
 * drawing it on a layer of its own) and maps the mouse itself calls them directly, with a function that maps a
 * window point to the UI's coordinates:
 *
 * @code
 * nkx::sdlpp::key_state keys;               // one per nk_context
 * nkx::sdlpp::use_sdl_clipboard(ctx);       // once
 *
 * nk_input_begin(ctx);
 * while (auto e = sdlpp::event_queue::poll()) {
 *     nkx::sdlpp::input_event(ctx, keys, *e, [&](float x, float y) { return my_ui_point(x, y); });
 * }
 * nk_input_end(ctx);
 * @endcode
 *
 * Header-only: it needs lib_sdlpp and the core library, not the backend's library.
 */

#include <array>
#include <cstddef>
#include <string>
#include <type_traits>

#include <nuklearpp/detail/callback_failure.hh>
#include <nuklearpp/detail/text_edit.hh>
#include <nuklearpp/input.hh>
#include <nuklearpp/nuklear.hh>

#include <sdlpp/core/sdl.hh> // SDL, quiet under strict warnings
#include <sdlpp/events/events.hh>
#include <sdlpp/system/clipboard.hh>

namespace nkx::sdlpp {
    /**
     * @brief The keys an SDL host has given one Nuklear context: which of Nuklear's keys are held, and the mode Insert
     * toggles. Keep one per nk_context, for its whole life.
     *
     * Nuklear counts each key call: two in one frame read as a press. So a press withheld (Alt held, a letter without
     * Ctrl) sends nothing, and a release only goes to a key held.
     */
    class key_state {
        public:
            /**
             * @brief Feeds an SDL key event to `ctx` as Nuklear's keys.
             *
             * - Shift and Ctrl are Nuklear's; Enter (the keypad's too), Tab, Page Up and Page Down go through as they
             *   are.
             * - Home and End move the text cursor and scroll; Up, Down, Left, Right, Backspace and Delete edit, Left
             *   and Right by words with Ctrl.
             * - Ctrl with a letter is a text command (nkx::text_shortcut: A, Z, Y, R, C, V, X, B, E), Shift too
             *   (selecting); by the letter the keyboard layout gives the key.
             * - Escape resets the text mode; Insert toggles between inserting and replacing.
             * - With Alt held, keys are the application's (menus, accelerators; AltGr is Ctrl+Alt): no text editing,
             *   the rule the toolkit keeps for a focused field (nkx::text_edit_mods). A release still goes through.
             *
             * @param ctx The context, between nk_input_begin and nk_input_end.
             * @param k The key event, down or up.
             * @return True for a key Nuklear reads.
             */
            bool feed(nk_context* ctx, const SDL_KeyboardEvent& k) noexcept {
                const bool down = k.down;
                const bool ctrl = (k.mod & SDL_KMOD_CTRL) != 0;
                const bool edits = down && nkx::text_edit_mods((k.mod & SDL_KMOD_ALT) != 0);
                const auto key = [&](nk_keys which, bool pressed) {
                    bool& held = m_held[static_cast <std::size_t>(which)];
                    if (pressed || held) {
                        nk_input_key(ctx, which, pressed ? nk_true : nk_false);
                        held = pressed;
                    }
                };
                switch (k.key) {
                    case SDLK_RSHIFT:
                    case SDLK_LSHIFT: key(NK_KEY_SHIFT, down); break;
                    case SDLK_RCTRL:
                    case SDLK_LCTRL: key(NK_KEY_CTRL, down); break;
                    case SDLK_DELETE: key(NK_KEY_DEL, edits); break;
                    case SDLK_RETURN:
                    case SDLK_KP_ENTER: key(NK_KEY_ENTER, down); break;
                    case SDLK_TAB: key(NK_KEY_TAB, down); break;
                    case SDLK_BACKSPACE: key(NK_KEY_BACKSPACE, edits); break;
                    case SDLK_HOME:
                        key(NK_KEY_TEXT_START, edits);
                        key(NK_KEY_SCROLL_START, down);
                        break;
                    case SDLK_END:
                        key(NK_KEY_TEXT_END, edits);
                        key(NK_KEY_SCROLL_END, down);
                        break;
                    case SDLK_PAGEDOWN: key(NK_KEY_SCROLL_DOWN, down); break;
                    case SDLK_PAGEUP: key(NK_KEY_SCROLL_UP, down); break;
                    case SDLK_A:
                    case SDLK_Z:
                    case SDLK_Y:
                    case SDLK_R:
                    case SDLK_C:
                    case SDLK_V:
                    case SDLK_X:
                    case SDLK_B:
                    case SDLK_E: {
                        // (one table with the toolkit's: nkx::text_shortcut)
                        const char32_t letter = U'A' + static_cast <char32_t>(k.key - SDLK_A);
                        key(static_cast <nk_keys>(*nkx::text_shortcut(letter)), edits && ctrl);
                        break;
                    }
                    case SDLK_UP: key(NK_KEY_UP, edits); break;
                    case SDLK_DOWN: key(NK_KEY_DOWN, edits); break;
                    case SDLK_ESCAPE: key(NK_KEY_TEXT_RESET_MODE, down); break;
                    case SDLK_INSERT:
                        if (down) {
                            m_insert_mode = !m_insert_mode;
                        }
                        key(m_insert_mode ? NK_KEY_TEXT_INSERT_MODE : NK_KEY_TEXT_REPLACE_MODE, down);
                        break;
                    case SDLK_LEFT:
                    case SDLK_RIGHT: {
                        // (by words with Ctrl; a release lets go of whichever is held, Ctrl changed meanwhile or not)
                        const bool left = k.key == SDLK_LEFT;
                        const nk_keys word = left ? NK_KEY_TEXT_WORD_LEFT : NK_KEY_TEXT_WORD_RIGHT;
                        const nk_keys plain = left ? NK_KEY_LEFT : NK_KEY_RIGHT;
                        if (down) {
                            key(ctrl ? plain : word, false);
                            key(ctrl ? word : plain, edits);
                        } else {
                            key(word, false);
                            key(plain, false);
                        }
                        break;
                    }
                    default: return false;
                }
                return true;
            }

            /**
             * @brief Releases every key `ctx` holds: for a host that stops giving the context events (its window is
             * hidden, another takes the keyboard), so no key stays down in Nuklear until its next press.
             * @param ctx The context, between nk_input_begin and nk_input_end.
             */
            void release_all(nk_context* ctx) noexcept {
                for (std::size_t i = 0; i < m_held.size(); ++i) {
                    if (m_held[i]) {
                        nk_input_key(ctx, static_cast <nk_keys>(i), nk_false);
                        m_held[i] = false;
                    }
                }
            }

        private:
            std::array <bool, NK_KEY_MAX> m_held{}; ///< Nuklear's keys pressed and not released yet
            bool m_insert_mode{false};              ///< the mode Insert set last (Nuklear starts inserting)
    };

    /**
     * @brief Feeds UTF-8 text (an SDL text event's, an input method's commit) to `ctx`: one Nuklear rune per
     * character.
     * @param ctx The context, between nk_input_begin and nk_input_end.
     * @param text The text; null is nothing.
     */
    inline void input_text(nk_context* ctx, const char* text) noexcept {
        if (text == nullptr) {
            return;
        }
        int left = static_cast <int>(SDL_strlen(text));
        while (left > 0) {
            nk_rune rune = 0;
            const int used = nk_utf_decode(text, &rune, left);
            if (used <= 0) {
                break;
            }
            nk_input_unicode(ctx, rune);
            text += used;
            left -= used;
        }
    }

    /**
     * @brief Moves Nuklear's mouse to `at`, in the UI's coordinates. Kept as floats (nk_input_motion would round
     * them).
     * @param ctx The context, between nk_input_begin and nk_input_end.
     * @param at The mouse's position.
     */
    inline void input_motion(nk_context* ctx, struct nk_vec2 at) noexcept {
        auto& mouse = ctx->input.mouse;
        mouse.pos.x = at.x;
        mouse.pos.y = at.y;
        mouse.delta.x = mouse.pos.x - mouse.prev.x;
        mouse.delta.y = mouse.pos.y - mouse.prev.y;
    }

    /**
     * @brief Feeds an SDL mouse button event to `ctx`, at `at` in the UI's coordinates; a left button's second
     * click is also Nuklear's double click.
     * @param ctx The context, between nk_input_begin and nk_input_end.
     * @param b The button event, down or up.
     * @param at Where the mouse is, in the UI's coordinates.
     * @return True for a button Nuklear reads (left, middle, right, X1, X2).
     */
    inline bool input_button(nk_context* ctx, const SDL_MouseButtonEvent& b, struct nk_vec2 at) noexcept {
        const int x = static_cast <int>(at.x);
        const int y = static_cast <int>(at.y);
        const nk_bool down = b.down ? nk_true : nk_false;
        switch (b.button) {
            case SDL_BUTTON_LEFT:
                if (b.clicks > 1) {
                    nk_input_button(ctx, NK_BUTTON_DOUBLE, x, y, down);
                }
                nk_input_button(ctx, NK_BUTTON_LEFT, x, y, down);
                return true;
            case SDL_BUTTON_MIDDLE: nk_input_button(ctx, NK_BUTTON_MIDDLE, x, y, down); return true;
            case SDL_BUTTON_RIGHT: nk_input_button(ctx, NK_BUTTON_RIGHT, x, y, down); return true;
            case SDL_BUTTON_X1: nk_input_button(ctx, NK_BUTTON_X1, x, y, down); return true;
            case SDL_BUTTON_X2: nk_input_button(ctx, NK_BUTTON_X2, x, y, down); return true;
            default: return false;
        }
    }

    /**
     * @brief Feeds an SDL wheel event to `ctx`, as SDL reports it (the platform's natural scrolling included).
     * @param ctx The context, between nk_input_begin and nk_input_end.
     * @param w The wheel event.
     */
    inline void input_wheel(nk_context* ctx, const SDL_MouseWheelEvent& w) noexcept {
        nk_input_scroll(ctx, nk_vec2(w.x, w.y));
    }

    /**
     * @brief Feeds an SDL event to `ctx`: keys (through `keys`), mouse buttons, motion, the wheel and text.
     *
     * @param ctx The context, between nk_input_begin and nk_input_end.
     * @param keys The context's key state.
     * @param e The event, its mouse positions in the window's coordinates.
     * @param to_ui Maps a window point (x, y) to the UI's coordinates, as an nk_vec2.
     * @return True for an event Nuklear reads.
     */
    template<typename ToUi>
        requires std::is_invocable_r_v <struct nk_vec2, ToUi&, float, float>
    bool input_event(nk_context* ctx, key_state& keys, const SDL_Event& e, ToUi&& to_ui) {
        switch (e.type) {
            case SDL_EVENT_KEY_UP:
            case SDL_EVENT_KEY_DOWN:
                return keys.feed(ctx, e.key);
            case SDL_EVENT_MOUSE_BUTTON_UP:
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                return input_button(ctx, e.button, to_ui(e.button.x, e.button.y));
            case SDL_EVENT_MOUSE_MOTION:
                input_motion(ctx, to_ui(e.motion.x, e.motion.y));
                return true;
            case SDL_EVENT_MOUSE_WHEEL:
                input_wheel(ctx, e.wheel);
                return true;
            case SDL_EVENT_TEXT_INPUT:
                input_text(ctx, e.text.text);
                return true;
            default:
                return false;
        }
    }

    /**
     * @brief As above, for an event from lib_sdlpp's queue.
     * @param ctx The context, between nk_input_begin and nk_input_end.
     * @param keys The context's key state.
     * @param e The event, its mouse positions in the window's coordinates.
     * @param to_ui Maps a window point (x, y) to the UI's coordinates, as an nk_vec2.
     * @return True for an event Nuklear reads.
     */
    template<typename ToUi>
        requires std::is_invocable_r_v <struct nk_vec2, ToUi&, float, float>
    bool input_event(nk_context* ctx, key_state& keys, const ::sdlpp::event& e, ToUi&& to_ui) {
        return input_event(ctx, keys, e.raw(), to_ui);
    }

    namespace detail {
        // Nuklear passes a glyph count where its API says bytes (Nuklear PR #841): the copy converts it, the paste
        // goes through paste_utf8. Both run inside Nuklear's C code, which an exception may not cross: what they throw
        // (an allocation failing) is kept, and the field that called Nuklear throws it once Nuklear has returned
        // (nkx::detail::keep_callback_failure). The copy or the paste is then lost, and the field's frame with it:
        // the text stays as it was (a cut whose copy failed keeps its text). A
        // failure SDL reports (no clipboard to set) loses the copy quietly, and SDL gives an empty paste for one.
        inline void copy_to_clipboard(nk_handle, const char* text, int glyphs) noexcept {
            if (text == nullptr || glyphs <= 0) {
                return;
            }
            try {
                (void) ::sdlpp::clipboard::set_text(std::string(text, nkx::detail::glyph_bytes(text, glyphs)));
            } catch (...) {
                nkx::detail::keep_callback_failure();
            }
        }

        inline void paste_from_clipboard(nk_handle, struct nk_text_edit* edit) noexcept {
            if (edit == nullptr) {
                return;
            }
            try {
                (void) nkx::detail::paste_utf8(*edit, ::sdlpp::clipboard::get_text());
            } catch (...) {
                nkx::detail::keep_callback_failure();
            }
        }
    }

    /**
     * @brief Connects `ctx`'s text fields to SDL's clipboard: Ctrl+C and Ctrl+X copy to it, Ctrl+V pastes from it.
     *
     * A copy or a paste that throws (an allocation failing) can't throw through Nuklear: the nkx::edit or
     * nkx::property call whose field did it throws it, after Nuklear's call returns. A field placed with Nuklear's own
     * calls loses the copy or the paste, and the next of those nkx calls on the thread throws instead.
     * @param ctx The context.
     */
    inline void use_sdl_clipboard(nk_context* ctx) noexcept {
        ctx->clip.copy = &detail::copy_to_clipboard;
        ctx->clip.paste = &detail::paste_from_clipboard;
    }
}
