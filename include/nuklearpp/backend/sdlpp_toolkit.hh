#pragma once

/**
 * @file sdlpp_toolkit.hh
 * @brief Feeds SDL keys to the toolkit (nkx::ui), for applications that use both the lib_sdlpp backend and the toolkit.
 *
 * Header-only: it needs lib_sdlpp and `nuklearpp_ui`, not the backend's library (`nuklearpp_sdlpp`), so a host that
 * draws Nuklear itself uses it too, with nkx::sdlpp::input_event (sdlpp_input.hh) for Nuklear's input.
 *
 * Nuklear's keys have no Alt, Space, letters or function keys, so the toolkit takes keys of its own: pass every SDL
 * event to nkx::sdlpp::toolkit_event (or key events to nkx::sdlpp::toolkit_key), and every event, keys included, to
 * the backend's context too. The toolkit doesn't consume anything: Nuklear's text fields need the same keys.
 *
 * @code
 * void handle_event(const SDL_Event& e) {
 *     nkx::sdlpp::toolkit_event(toolkit, e); // keys, for the toolkit's focus, mnemonics, menus, shortcuts
 *     ui->handle_sdl_event(e);               // everything, for Nuklear
 * }
 * @endcode
 */

#include <nuklearpp/ui/context.hh>
#include <nuklearpp/ui/keyboard.hh>

#include <sdlpp/core/sdl.hh> // SDL, quiet under strict warnings
#include <sdlpp/events/events.hh>

#include <cctype>

namespace nkx::sdlpp {
    namespace detail {
        /// The character of a symbol key or a keypad key (US layout), or 0.
        [[nodiscard]] inline char symbol_of(SDL_Keycode key, bool shift) noexcept {
            switch (key) {
                case SDLK_KP_PLUS: return '+';
                case SDLK_KP_MINUS: return '-';
                case SDLK_KP_MULTIPLY: return '*';
                case SDLK_KP_DIVIDE: return '/';
                case SDLK_KP_PERIOD: return '.';
                case SDLK_KP_EQUALS: return '=';
                case SDLK_EQUALS: return shift ? '+' : '=';
                case SDLK_MINUS: return shift ? '_' : '-';
                case SDLK_SLASH: return shift ? '?' : '/';
                case SDLK_PERIOD: return shift ? '>' : '.';
                case SDLK_COMMA: return shift ? '<' : ',';
                case SDLK_SEMICOLON: return shift ? ':' : ';';
                default:
                    if (key >= SDLK_KP_1 && key <= SDLK_KP_9) {
                        return static_cast<char>('1' + (key - SDLK_KP_1));
                    }
                    return key == SDLK_KP_0 ? '0' : 0;
            }
        }
    }

    /**
     * @brief Reports an SDL key event to the toolkit (pass the event on to the backend's context as well).
     *
     * Keys reported: Tab, Enter, Space, Backspace, Del, Insert, the arrows, Home, End, Page Up, Page Down, F1 to F12,
     * Shift, Ctrl, Alt, Escape, letters, digits and the symbol and keypad keys the toolkit reads.
     * - Escape is the toolkit's Escape: it closes the innermost menu, popup or modal, or leaves a menu bar lit by Alt.
     *   Held, it doesn't repeat. An application quitting on Escape asks `toolkit.wants_escape()` first.
     * - Letters are the keyboard layout's own character (any script; SDL's events give a layout of another script's
     *   letter keys as Latin letters), together with the key's Latin letter, which shortcuts use so that they
     *   work whatever the layout.
     * - Digits, shifted digits and symbol keys are the US layout's.
     * - Modifier keys are reported too (Alt alone opens the menu bar).
     *
     * @param toolkit The toolkit's context.
     * @param k       The SDL key event (down or up).
     * @return True for a key the toolkit reads, not whether the UI used it.
     */
    inline bool toolkit_key(nkx::ui::context& toolkit, const SDL_KeyboardEvent& k) {
        using nkx::ui::key;
        const nkx::ui::modifiers mods{.shift = (k.mod & SDL_KMOD_SHIFT) != 0, .ctrl = (k.mod & SDL_KMOD_CTRL) != 0,
                                      .alt = (k.mod & SDL_KMOD_ALT) != 0};
        if (k.key == SDLK_ESCAPE) {
            if (!k.repeat) {
                toolkit.key_event(key::escape, k.down); // with any modifiers: Shift+Esc cancels too, as in Windows
            }
            return true;
        }
        key which = key::none;
        char32_t ch = 0;
        char32_t latin = 0;
        // The layout's own character for the key (without SDL's Latin-letters keycode option)
        const SDL_Keycode own = SDL_GetKeyFromScancode(k.scancode, SDL_KMOD_NONE, false);
        switch (k.key) {
            case SDLK_TAB: which = key::tab; break;
            case SDLK_RETURN: case SDLK_KP_ENTER: which = key::enter; break;
            case SDLK_SPACE: which = key::space; break;
            case SDLK_BACKSPACE: which = key::backspace; break;
            case SDLK_DELETE: which = key::del; break;
            case SDLK_INSERT: which = key::insert; break;
            case SDLK_UP: which = key::up; break;
            case SDLK_DOWN: which = key::down; break;
            case SDLK_LEFT: which = key::left; break;
            case SDLK_RIGHT: which = key::right; break;
            case SDLK_HOME: which = key::home; break;
            case SDLK_END: which = key::end; break;
            case SDLK_PAGEUP: which = key::page_up; break;
            case SDLK_PAGEDOWN: which = key::page_down; break;
            case SDLK_LSHIFT: case SDLK_RSHIFT: which = key::shift; break;
            case SDLK_LCTRL: case SDLK_RCTRL: which = key::ctrl; break;
            case SDLK_LALT: case SDLK_RALT: which = key::alt; break;
            default: {
                if (k.key >= SDLK_F1 && k.key <= SDLK_F12) {
                    which = static_cast<key>(static_cast<int>(key::f1) + static_cast<int>(k.key - SDLK_F1));
                } else if ((k.key >= SDLK_A && k.key <= SDLK_Z) || (k.key >= SDLK_0 && k.key <= SDLK_9)) {
                    which = key::character;
                    ch = static_cast<char32_t>(std::toupper(static_cast<int>(k.key)));
                    if (mods.shift && k.key >= SDLK_0 && k.key <= SDLK_9) {
                        ch = static_cast<unsigned char>(")!@#$%^&*("[k.key - SDLK_0]); // over the digits (US)
                    }
                } else if (const char sym = detail::symbol_of(k.key, mods.shift); sym != 0) {
                    which = key::character;
                    ch = static_cast<unsigned char>(sym);
                }
                // A letter of the layout's own on a key that isn't a digit (a Cyrillic layout's letters, its
                // punctuation keys' letters): that is the character; what SDL's event gave stays for shortcuts
                const bool digit = k.key >= SDLK_0 && k.key <= SDLK_9;
                const auto letter = static_cast<char32_t>(own);
                if ((own & SDLK_SCANCODE_MASK) == 0 && own >= 0x80 && !digit &&
                    nkx::ui::upper_case(letter) != letter) {
                    latin = which == key::character ? ch : 0;
                    which = key::character;
                    ch = letter;
                }
                break;
            }
        }
        if (which != key::none) {
            toolkit.key_event(which, k.down, mods, ch, latin);
        }
        return which != key::none;
    }

    /**
     * @brief As toolkit_key(), for any SDL event: its key events go to the toolkit, other events are ignored.
     *
     * Pass every event, and pass it on to the backend's context too.
     *
     * @param toolkit The toolkit's context.
     * @param e       The event.
     * @return True for a key the toolkit reads, as context::handle_event is true for an event Nuklear takes; not
     *         whether the UI used it.
     */
    inline bool toolkit_event(nkx::ui::context& toolkit, const SDL_Event& e) {
        if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) {
            return toolkit_key(toolkit, e.key);
        }
        return false;
    }

    /**
     * @brief As above, for an event from lib_sdlpp's queue, as context::handle_event takes it.
     * @param toolkit The toolkit's context.
     * @param e       The event.
     * @return True for a key the toolkit reads.
     */
    inline bool toolkit_event(nkx::ui::context& toolkit, const ::sdlpp::event& e) {
        return toolkit_event(toolkit, e.raw());
    }
}
