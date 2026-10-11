/**
 * @file test_sdlpp_toolkit.cc
 * @brief SDL keys for the toolkit (nkx::sdlpp::toolkit_key, docs/design/toolkit.md §15.5): an SDL key event becomes
 * the toolkit's key, with its modifiers and character; Escape is the toolkit's Escape
 */

#include <doctest/doctest.h>
#include <nuklearpp/backend/sdlpp_toolkit.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/ui/ui.hh>
#include <nuklearpp/window.hh>

#include <optional>

#include "ui_frames.hh"

namespace {
    SDL_Event key_event(SDL_Keycode key, SDL_Scancode scancode, SDL_Keymod mod, bool down, bool repeat = false) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.key = key;
        e.key.scancode = scancode;
        e.key.mod = mod;
        e.key.down = down;
        e.key.repeat = repeat;
        return e;
    }

    /// The key press the toolkit gets for one SDL key pressed and released
    std::optional<nkx::ui::key_press> press_of(SDL_Keycode key, SDL_Scancode scancode, SDL_Keymod mod) {
        ui_test::menu_frames f;
        nkx::sdlpp::toolkit_event(*f.ui, key_event(key, scancode, mod, true));
        nkx::sdlpp::toolkit_event(*f.ui, key_event(key, scancode, mod, false));
        std::optional<nkx::ui::key_press> got;
        f.run(ui_test::move(0, 0), [&](nkx::ui::context& ui) { got = nkx::ui::next_key(ui); });
        return got;
    }
}

TEST_SUITE("sdlpp::toolkit") {
    TEST_CASE("keys become the toolkit's: letters, digits, shifted digits, symbols, keypad, function keys") {
        using key = nkx::ui::key;
        struct sample {
            SDL_Keycode code;
            SDL_Scancode scancode;
            SDL_Keymod mod;
            key expected;
            char32_t ch;
        };
        const sample samples[] = {
            {SDLK_A, SDL_SCANCODE_A, SDL_KMOD_LALT, key::character, U'A'},
            {SDLK_7, SDL_SCANCODE_7, SDL_KMOD_NONE, key::character, U'7'},
            {SDLK_8, SDL_SCANCODE_8, SDL_KMOD_LSHIFT, key::character, U'*'}, // over the digit (US)
            {SDLK_EQUALS, SDL_SCANCODE_EQUALS, SDL_KMOD_LSHIFT, key::character, U'+'},
            {SDLK_KP_5, SDL_SCANCODE_KP_5, SDL_KMOD_NONE, key::character, U'5'},
            {SDLK_KP_MULTIPLY, SDL_SCANCODE_KP_MULTIPLY, SDL_KMOD_NONE, key::character, U'*'},
            {SDLK_TAB, SDL_SCANCODE_TAB, SDL_KMOD_LSHIFT, key::tab, 0},
            {SDLK_F4, SDL_SCANCODE_F4, SDL_KMOD_NONE, key::f4, 0},
            {SDLK_PAGEDOWN, SDL_SCANCODE_PAGEDOWN, SDL_KMOD_NONE, key::page_down, 0},
        };
        for (const sample& s : samples) {
            CAPTURE(s.code);
            const auto got = press_of(s.code, s.scancode, s.mod);
            REQUIRE(got.has_value());
            CHECK(got->k == s.expected);
            CHECK(got->ch == s.ch);
            CHECK(got->mods.alt == ((s.mod & SDL_KMOD_ALT) != 0));
            CHECK(got->mods.shift == ((s.mod & SDL_KMOD_SHIFT) != 0));
        }
    }

    TEST_CASE("Escape closes once (its release and its repeats do nothing); other events are ignored") {
        ui_test::menu_frames f;
        nkx::ui::open_popup(*f.ui, "p", {0, 0, 10, 10});
        const auto popup = [&](nkx::ui::context& ui) { nkx_ui_popup(ui, "p", {50, 50}) {} };
        f.run(ui_test::move(0, 0), popup);
        REQUIRE(f.ui->wants_escape());
        nkx::sdlpp::toolkit_event(*f.ui, key_event(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, SDL_KMOD_NONE, false));
        nkx::sdlpp::toolkit_event(*f.ui, key_event(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, SDL_KMOD_NONE, true, true));
        SDL_Event motion{};
        motion.type = SDL_EVENT_MOUSE_MOTION;
        nkx::sdlpp::toolkit_event(*f.ui, motion);
        f.run(ui_test::move(0, 0), popup);
        f.run(ui_test::move(0, 0), popup);
        CHECK(f.ui->wants_escape()); // a release, a repeat and a mouse event: still open
        nkx::sdlpp::toolkit_event(*f.ui, key_event(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, SDL_KMOD_LSHIFT, true));
        f.run(ui_test::move(0, 0), popup);
        f.run(ui_test::move(0, 0), popup);
        CHECK_FALSE(f.ui->wants_escape()); // Shift+Esc closes as Esc does
    }

    TEST_CASE("a menu bar lit by Alt wants Escape (an application quitting on it asks first)") {
        ui_test::menu_frames f;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_menubar(ui) {
                    nkx_ui_menu(ui, "&File") { (void)nkx::ui::menu_item(ui, "&Open"); }
                }
            }
        };
        f.run(ui_test::move(0, 0), body);
        nkx::sdlpp::toolkit_event(*f.ui, key_event(SDLK_LALT, SDL_SCANCODE_LALT, SDL_KMOD_LALT, true));
        nkx::sdlpp::toolkit_event(*f.ui, key_event(SDLK_LALT, SDL_SCANCODE_LALT, SDL_KMOD_NONE, false));
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(f.ui->wants_escape());
        nkx::sdlpp::toolkit_event(*f.ui, key_event(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, SDL_KMOD_NONE, true));
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK_FALSE(f.ui->wants_escape());
    }

    TEST_CASE("toolkit_event takes an sdlpp::event too, and says whether it was a key the toolkit reads (§32.6)") {
        ui_test::menu_frames f;
        CHECK(nkx::sdlpp::toolkit_event(*f.ui, ::sdlpp::event(key_event(SDLK_A, SDL_SCANCODE_A, SDL_KMOD_NONE, true))));
        CHECK(nkx::sdlpp::toolkit_event(*f.ui, key_event(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, SDL_KMOD_NONE, true)));
        SDL_Event motion{};
        motion.type = SDL_EVENT_MOUSE_MOTION;
        CHECK_FALSE(nkx::sdlpp::toolkit_event(*f.ui, motion));
        CHECK_FALSE(nkx::sdlpp::toolkit_event(*f.ui, key_event(SDLK_CAPSLOCK, SDL_SCANCODE_CAPSLOCK, SDL_KMOD_NONE, true)));
    }
}
