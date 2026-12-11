/**
 * @file test_ui_keyboard.cc
 * @brief Unit tests for the toolkit's keyboard: focus, Tab order, Space and Enter, mnemonics, shortcuts
 */

#include <doctest/doctest.h>
#include <nuklearpp/layout.hh>
#include <nuklearpp/popup.hh>
#include <nuklearpp/window.hh>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "ui_frames.hh"

using namespace ui_test;
using K = nkx::ui::key;

namespace {
    void hit(nkx::ui::context& ui, K k, nkx::ui::modifiers mods = {}, char32_t ch = 0) {
        ui.key_event(k, true, mods, ch);
        ui.key_event(k, false, mods, ch);
    }

    /// A colour nothing else in a frame has, given to the fields' carets: what Nuklear fills in it is the caret's.
    inline constexpr struct nk_color k_caret_color{1, 2, 3, 255};

    void mark_caret(nk_context& ctx) {
        ctx.style.edit.cursor_normal = k_caret_color;
        ctx.style.edit.cursor_hover = k_caret_color;
    }

    /// The rectangle Nuklear filled in k_caret_color last frame; none when it filled none
    [[nodiscard]] std::optional<struct nk_rect> caret_fill(const menu_frames& f) {
        for (std::size_t i = 0; i < f.fills.size(); ++i) {
            const struct nk_color c = f.fill_colors[i];
            if (c.r == k_caret_color.r && c.g == k_caret_color.g && c.b == k_caret_color.b) {
                return f.fills[i];
            }
        }
        return std::nullopt;
    }

    /// `caret` is where `drawn` is, each edge to the whole pixel Nuklear's draw commands keep
    [[nodiscard]] bool same_place(const nkx::rect& caret, const struct nk_rect& drawn) {
        const auto same_pixel = [](float a, float b) { return std::abs(a - b) <= 1.0f; };
        return same_pixel(caret.x, drawn.x) && same_pixel(caret.y, drawn.y) &&
               same_pixel(caret.x + caret.w, drawn.x + drawn.w) && same_pixel(caret.y + caret.h, drawn.y + drawn.h);
    }

    /// Three buttons, a labelled text field and a check box in a window
    struct form {
        std::string pressed;
        std::string name;
        bool focused_name = false;
        bool check = false;

        void operator()(nkx::ui::context& ui) {
            pressed.clear();
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 3) {
                    if (nkx::ui::button(ui, "&Alpha")) pressed = "alpha";
                    if (nkx::ui::button(ui, "&Beta")) pressed = "beta";
                    if (nkx::ui::button(ui, "&Gamma")) pressed = "gamma";
                }
                nkx_row(ui, 28, 2) {
                    nkx::ui::label(ui, "&Name:");
                    focused_name = nkx::ui::edit(ui, "name", name).focused;
                }
                nkx_row(ui, 28, 1) {
                    nkx::ui::checkbox(ui, "&Check", check);
                }
            }
        }
    };
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("a click on a part of the window that takes no focus leaves the focused field as it was: typing goes "
              "on at its caret, its text not selected") {
        menu_frames f;
        std::string text = "hello";
        bool focused = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { focused = nkx::ui::edit(ui, "name", text).focused; }
                nkx_row(ui, 28, 1) { nkx::label(ui, "nothing to focus here"); }
            }
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "W");
        f.run(move(0, 0), body);
        const auto at_text = f.where("hello");
        REQUIRE(at_text.has_value());
        const struct nk_vec2 end{at_text->x + 200, at_text->y}; // (past the text: the caret at its end)
        f.run(at(end), body);
        f.run(press_at(end), body);
        f.run(release_at(end), body);
        f.run(move(0, 0), body);
        REQUIRE(focused);
        const struct nk_vec2 empty{200, 150};
        f.run(at(empty), body);
        f.run(press_at(empty), body);
        f.run(release_at(empty), body);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run([](nk_context* c) { nk_input_char(c, 'X'); }, body);
        f.run(move(0, 0), body);
        CHECK(text == "helloX");
    }

    TEST_CASE("a window's default button takes Enter while no push button has the focus; a focused multi-line field "
              "keeps Enter for its new line") {
        menu_frames f;
        std::string name = "n", notes = "a";
        bool saved = false, other = false, multi = false;
        const auto body = [&](nkx::ui::context& ui) {
            saved = other = false;
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::edit(ui, "name", name); }
                nkx_row(ui, 80, 1) {
                    if (multi) {
                        (void)nkx::ui::edit(ui, "notes", notes, {.flags = nkx::edit_box});
                    }
                }
                nkx_row(ui, 28, 2) {
                    other = static_cast<bool>(nkx::ui::button(ui, "Other"));
                    saved = static_cast<bool>(nkx::ui::button(ui, "Save", {.is_default = true}));
                }
            }
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "W");
        f.run(move(0, 0), body);
        hit(*f.ui, K::enter);
        f.run(move(0, 0), body);
        CHECK(saved);
        CHECK_FALSE(other);
        // A multi-line field focused: Enter is its own
        multi = true;
        f.run(move(0, 0), body);
        const auto notes_at = f.where("a");
        REQUIRE(notes_at.has_value());
        f.run(press_at(*notes_at), body);
        f.run(release_at(*notes_at), body);
        hit(*f.ui, K::enter);
        f.run(move(0, 0), body);
        CHECK_FALSE(saved);
    }

    TEST_CASE("any_modal_open answers as the frame goes: from where a modal opened this frame is built, and between "
              "frames (§32.5)") {
        menu_frames f;
        bool open = false, before = false, after = false;
        const auto body = [&](nkx::ui::context& ui) {
            before = nkx::ui::any_modal_open(ui);
            nkx_ui_modal(ui, "M", open, {.size = {100, 60}}) {}
            after = nkx::ui::any_modal_open(ui);
        };
        f.run(move(0, 0), body);
        CHECK_FALSE(after);
        CHECK_FALSE(nkx::ui::any_modal_open(*f.ui));
        open = true;
        f.run(move(0, 0), body);
        CHECK_FALSE(before);
        CHECK(after); // (the frame it opened)
        CHECK(nkx::ui::any_modal_open(*f.ui));
        f.run(move(0, 0), body);
        CHECK(before);
        open = false;
        f.run(move(0, 0), body);
        CHECK_FALSE(nkx::ui::any_modal_open(*f.ui)); // (between frames: the last frame's, none)
    }

    TEST_CASE("two labels with one text and their own identities are two focus targets (one would trap: §32.2); "
              "the first's letter goes to its field") {
        menu_frames f;
        std::string first, second;
        bool first_focused = false, second_focused = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 2) {
                    nkx::ui::label(ui, "&Name:", {.identity = "name1"});
                    first_focused = nkx::ui::edit(ui, "first", first).focused;
                }
                nkx_row(ui, 28, 2) {
                    nkx::ui::label(ui, "&Name:", {.identity = "name2"});
                    second_focused = nkx::ui::edit(ui, "second", second).focused;
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit(*f.ui, K::character, {.alt = true}, U'N');
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(first_focused);
        CHECK_FALSE(second_focused);
    }

    TEST_CASE("Tab and Shift+Tab move the focus in build order; Space and Enter press the focused button") {
        menu_frames f;
        form s;
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::tab); // nothing focused: the first stop
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::space);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.pressed == "alpha");
        hit(*f.ui, K::tab);
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::enter);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.pressed == "beta");
        hit(*f.ui, K::tab, {.shift = true});
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::space);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.pressed == "alpha");
        hit(*f.ui, K::tab, {.shift = true}); // wraps to the last stop: the check box
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::space);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.check);
    }

    TEST_CASE("mnemonics: Alt+letter presses a control; a label's letter focuses the field after it") {
        menu_frames f;
        form s;
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::character, {.alt = true}, 'G');
        f.run(move(0, 0), std::ref(s));
        CHECK(s.pressed == "gamma");
        hit(*f.ui, K::character, {.alt = true}, 'N');
        f.run(move(0, 0), std::ref(s));
        f.run(move(0, 0), std::ref(s));
        CHECK(s.focused_name);
        // A plain letter outside a modal is no mnemonic
        hit(*f.ui, K::character, {}, 'B');
        f.run(move(0, 0), std::ref(s));
        CHECK(s.pressed.empty());
    }

    TEST_CASE("a text field focused by the keyboard has its text selected: typing replaces it") {
        menu_frames f;
        form s;
        s.name = "old";
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::character, {.alt = true}, 'N');
        f.run(move(0, 0), std::ref(s));
        f.run(move(0, 0), std::ref(s));
        REQUIRE(s.focused_name);
        f.run([](nk_context* c) { nk_input_char(c, 'x'); }, std::ref(s));
        CHECK(s.name == "x");
    }

    TEST_CASE("a click focuses what it hits") {
        menu_frames f;
        form s;
        f.run(move(0, 0), std::ref(s));
        const auto beta = f.where("Beta");
        REQUIRE(beta.has_value());
        f.run(press_at(*beta), std::ref(s));
        f.run(release_at(*beta), std::ref(s));
        CHECK(s.pressed == "beta");
        hit(*f.ui, K::space);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.pressed == "beta");
    }

    TEST_CASE("shortcuts: the keys with exactly their modifiers, once") {
        menu_frames f;
        int opened = 0;
        const auto body = [&](nkx::ui::context& ui) {
            if (nkx::ui::take_key(ui, "Ctrl+O")) ++opened;
            if (nkx::ui::take_key(ui, "Ctrl+O")) ++opened; // used up by the first
        };
        hit(*f.ui, K::character, {.ctrl = true}, 'O');
        f.run(move(0, 0), body);
        CHECK(opened == 1);
        hit(*f.ui, K::character, {.shift = true, .ctrl = true}, 'O');
        f.run(move(0, 0), body);
        CHECK(opened == 1);
        f.run(move(0, 0), body);
        CHECK(opened == 1);
    }

    TEST_CASE("a dialog opened again starts at its first stop, not where its focus was when it closed") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool open = true;
        int pressed = -1;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_dialog(ui, "D", open, {.size = {300, 120}}) {
                if (const std::optional<int> b = nkx::ui::dialog_buttons(ui, {"&OK", "&Cancel"}, {.default_index = 0, .cancel_index = 1})) {
                    pressed = *b;
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab); // to Cancel
        f.run(move(0, 0), body);
        open = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body); // Nuklear frees the closed dialog's window
        open = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit(*f.ui, K::space);
        f.run(move(0, 0), body);
        CHECK(pressed == 0); // OK
    }

    TEST_CASE("a modal takes the focus: its first stop; Enter presses the focused button, not the default") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool open = true;
        int pressed = -1;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_dialog(ui, "D", open, {.size = {300, 120}}) {
                if (const std::optional<int> b = nkx::ui::dialog_buttons(ui, {"&OK", "&Cancel"}, {.default_index = 0, .cancel_index = 1})) {
                    pressed = *b;
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body); // focused: OK, its first stop
        hit(*f.ui, K::tab);
        f.run(move(0, 0), body);
        hit(*f.ui, K::enter);
        f.run(move(0, 0), body);
        CHECK(pressed == 1);
        pressed = -1;
        hit(*f.ui, K::character, {}, 'O'); // a plain letter is a mnemonic in a modal
        f.run(move(0, 0), body);
        CHECK(pressed == 0);
    }

    TEST_CASE("list keys: Down moves and selects, Shift extends, Enter activates, End scrolls to the end") {
        menu_frames f;
        nkx::ui::list_state files;
        int activated = -1;
        int last_built = -1;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_list(ui, "files", files, 500, {.height = 200, .multi = true}) {
                    for (const int i : nkx::ui::visible_rows(ui)) {
                        last_built = i;
                        if (nkx::ui::list_row(ui, i, {std::to_string(i)}).activated) activated = i;
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab); // the list is the only stop
        f.run(move(0, 0), body);
        hit(*f.ui, K::down);
        f.run(move(0, 0), body);
        hit(*f.ui, K::down);
        f.run(move(0, 0), body);
        CHECK(files.focus_row == 1);
        CHECK(files.selection == std::vector<int>{1});
        hit(*f.ui, K::down, {.shift = true});
        f.run(move(0, 0), body);
        CHECK(files.selection == std::vector<int>{1, 2});
        hit(*f.ui, K::enter);
        f.run(move(0, 0), body);
        CHECK(activated == 2);
        hit(*f.ui, K::end);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body); // scrolled from this frame on
        CHECK(files.focus_row == 499);
        CHECK(last_built == 499);
    }

    TEST_CASE("tab bar keys: Ctrl+Tab anywhere in the window; Left and Right when it has the focus") {
        menu_frames f;
        int tab = -1;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                tab = nkx::ui::tab_bar(ui, "tabs", {"One", "Two", "Three"});
            }
        };
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab, {.ctrl = true});
        f.run(move(0, 0), body);
        CHECK(tab == 1);
        hit(*f.ui, K::tab, {.shift = true, .ctrl = true});
        f.run(move(0, 0), body);
        CHECK(tab == 0);
        hit(*f.ui, K::tab); // focus the bar
        f.run(move(0, 0), body);
        hit(*f.ui, K::right);
        f.run(move(0, 0), body);
        hit(*f.ui, K::right);
        f.run(move(0, 0), body);
        CHECK(tab == 2);
        hit(*f.ui, K::right); // no further
        f.run(move(0, 0), body);
        CHECK(tab == 2);
    }

    TEST_CASE("menus by keyboard: Alt lights the bar; arrows, Enter, Escape; Alt+letter; letters; submenus") {
        menu_frames f;
        std::string chosen;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_menu_at(ui, "sys", nk_rect(2, 2, 16, 16), {.group = "bar", .system_box = true}) {
                    if (nkx::ui::menu_item(ui, "&Close")) chosen = "close";
                }
                nkx_ui_menu_at(ui, "&File", nk_rect(20, 2, 40, 16), {.group = "bar"}) {
                    if (nkx::ui::menu_item(ui, "&Open\tCtrl+O")) chosen = "open";
                    nkx::ui::menu_separator(ui);
                    nkx_ui_submenu(ui, "&Recent") {
                        if (nkx::ui::menu_item(ui, "&1 a.txt")) chosen = "a";
                    }
                    if (nkx::ui::menu_item(ui, "E&xit")) chosen = "exit";
                }
                nkx_ui_menu_at(ui, "&Edit", nk_rect(60, 2, 40, 16), {.group = "bar"}) {
                    if (nkx::ui::menu_item(ui, "&Undo")) chosen = "undo";
                }
            }
        };
        const auto step = [&](K k, nkx::ui::modifiers mods = {}, char32_t ch = 0) {
            hit(*f.ui, k, mods, ch);
            f.run(move(0, 0), body);
        };
        f.run(move(0, 0), body);
        f.ui->key_event(K::alt, true);
        f.ui->key_event(K::alt, false); // Alt alone
        f.run(move(0, 0), body);
        CHECK(nkx::ui::is_menu_lit(*f.ui, "&File", "bar")); // the first title that isn't a system box
        CHECK_FALSE(nkx::ui::is_menu_open(*f.ui, "&File", "bar"));
        step(K::right);
        CHECK(nkx::ui::is_menu_lit(*f.ui, "&Edit", "bar"));
        step(K::down);
        CHECK(nkx::ui::is_menu_open(*f.ui, "&Edit", "bar"));
        f.run(move(0, 0), body); // laid out: its first item highlighted
        step(K::enter);
        CHECK(chosen == "undo");

        // Alt+letter opens a title; a letter chooses its item
        chosen.clear();
        step(K::character, {.alt = true}, 'F');
        CHECK(nkx::ui::is_menu_open(*f.ui, "&File", "bar"));
        f.run(move(0, 0), body);
        step(K::character, {}, 'X');
        CHECK(chosen == "exit");

        // Down skips the separator; Right opens the submenu, Left closes it; Escape goes back to the bar, then off
        chosen.clear();
        step(K::character, {.alt = true}, 'F');
        f.run(move(0, 0), body);
        step(K::down); // Open -> Recent
        step(K::right);
        f.run(move(0, 0), body);
        step(K::enter);
        CHECK(chosen == "a");
        step(K::character, {.alt = true}, 'F');
        f.run(move(0, 0), body);
        step(K::escape);
        CHECK_FALSE(nkx::ui::is_menu_open(*f.ui, "&File", "bar"));
        CHECK(nkx::ui::is_menu_lit(*f.ui, "&File", "bar"));
        step(K::escape);
        CHECK_FALSE(nkx::ui::is_menu_lit(*f.ui, "&File", "bar"));

        // Right at the end of a menu moves to the next title; Alt+Space opens the system box; F10 is Alt
        step(K::character, {.alt = true}, 'F');
        f.run(move(0, 0), body);
        step(K::right);
        CHECK(nkx::ui::is_menu_open(*f.ui, "&Edit", "bar"));
        step(K::escape);
        step(K::escape);
        step(K::space, {.alt = true});
        CHECK(nkx::ui::is_menu_open(*f.ui, "sys", "bar"));
        step(K::escape);
        step(K::escape);
        step(K::f10);
        CHECK(nkx::ui::is_menu_lit(*f.ui, "&File", "bar"));
    }
}

TEST_SUITE("ui::menu") {
    TEST_CASE("F10 is the menu key only: it lights the window's menu bar and the window's take_key doesn't see it; "
              "without a bar it is the application's key (§31.10)") {
        for (const bool bar : {true, false}) {
            CAPTURE(bar);
            menu_frames f;
            int f10 = 0;
            const auto body = [&](nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                    if (bar) {
                        nkx_ui_menubar(ui) {
                            nkx_ui_menu(ui, "&File") { (void)nkx::ui::menu_item(ui, "E&xit"); }
                        }
                    }
                    f10 += nkx::ui::take_key(ui, "F10") ? 1 : 0;
                }
            };
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            f.ui->key_event(nkx::ui::key::f10);
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
            CHECK(nkx::ui::is_menu_lit(*f.ui, "&File", "W") == bar);
            CHECK(f10 == (bar ? 0 : 1));
            // Again: the bar goes out
            f.ui->key_event(nkx::ui::key::f10);
            f.run(move(0, 0), body);
            CHECK_FALSE(nkx::ui::is_menu_lit(*f.ui, "&File", "W"));
            CHECK(f10 == (bar ? 0 : 2));
        }
    }
}

TEST_SUITE("ui::combo_box") {
    namespace {
        struct combo_form {
            std::vector<std::string> items{"Accessories", "Games", "Main", "StartUp"};
            int selected = 0;
            int changes = 0;
            void operator()(nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                    nkx_row(ui, 28, 1) {
                        if (nkx::ui::combo_box(ui, "groups", selected, items, {.visible_rows = 3})) {
                            ++changes;
                        }
                    }
                }
            }
        };
    }

    TEST_CASE("a click drops the list down; a click on an item chooses it") {
        menu_frames f;
        combo_form s;
        f.run(move(0, 0), std::ref(s));
        f.run(press(100, 10), std::ref(s));
        f.run(release(100, 10), std::ref(s));
        f.run(move(100, 10), std::ref(s));
        const auto games = f.where("Games");
        REQUIRE(games.has_value());
        CHECK_FALSE(f.where("StartUp").has_value()); // three rows show
        f.run(at(*games), std::ref(s));
        f.run(press_at(*games), std::ref(s));
        f.run(release_at(*games), std::ref(s));
        f.run(move(0, 0), std::ref(s));
        CHECK(s.selected == 1);
        CHECK(s.changes == 1);
        CHECK_FALSE(f.where("Main").has_value()); // the list is up
    }

    TEST_CASE("keys: Down chooses in the box; Alt+Down drops it, Down and Enter choose; Escape takes it up") {
        menu_frames f;
        combo_form s;
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::tab);
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::down);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.selected == 1);
        hit(*f.ui, K::down, {.alt = true});
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::down);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.selected == 1); // the highlight moved, not the choice
        hit(*f.ui, K::enter);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.selected == 2);
        hit(*f.ui, K::f4);
        f.run(move(0, 0), std::ref(s));
        CHECK(f.ui->wants_escape());
        f.ui->key_escape();
        f.run(move(0, 0), std::ref(s));
        f.run(move(0, 0), std::ref(s));
        CHECK_FALSE(f.ui->wants_escape());
        CHECK(s.selected == 2);
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("under a modal, Alt+letter is the dialog's, not a menu title's declared outside the windows") {
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool open = true;
        bool field_focused = false;
        std::string text;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_menu_at(ui, "&File", nk_rect(0, 0, 40, 20)) {
                (void)nkx::ui::menu_item(ui, "&New");
            }
            nkx_ui_dialog(ui, "D", open, {.size = {300, 140}}) {
                nkx_row(ui, 20, 1) { nkx::ui::label(ui, "&File Name:"); }
                nkx_row(ui, 28, 1) { field_focused = nkx::ui::edit(ui, "file", text).focused; }
                (void)nkx::ui::dialog_buttons(ui, {"OK", "Cancel"}, {.default_index = 0, .cancel_index = 1});
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab); // off the field
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        REQUIRE_FALSE(field_focused);
        hit(*f.ui, K::character, {.alt = true}, 'F');
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(field_focused);
        CHECK_FALSE(nkx::ui::any_menu_open(*f.ui));
    }

    TEST_CASE("Tab into a text field shorter than the one before: its own text is selected") {
        // Nuklear's field takes its selection from its window's edit state and asserts on one past its text
        menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool open = true;
        std::string command = "NOTEPAD.EXE", directory, key = "ab";
        bool directory_focused = false, command_focused = false, key_focused = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_dialog(ui, "D", open, {.size = {300, 160}}) {
                nkx_row(ui, 28, 1) { command_focused = nkx::ui::edit(ui, "command", command).focused; }
                nkx_row(ui, 28, 1) { directory_focused = nkx::ui::edit(ui, "directory", directory).focused; }
                nkx_row(ui, 28, 1) { key_focused = nkx::ui::edit(ui, "key", key).focused; }
            }
        };
        const auto frames = [&] {
            for (int i = 0; i < 3; ++i) {
                f.run(move(0, 0), body);
            }
        };
        frames();
        REQUIRE(command_focused); // the dialog's first field, its text selected
        hit(*f.ui, K::tab);
        frames();
        CHECK(directory_focused); // empty: nothing selected past its end
        hit(*f.ui, K::tab, {.shift = true});
        frames();
        REQUIRE(command_focused);
        hit(*f.ui, K::tab);
        hit(*f.ui, K::tab);
        frames();
        REQUIRE(key_focused);
        const struct nk_window* d = nk_window_find(&f.ctx, "D");
        CHECK(d->edit.sel_start == 0); // its own two letters
        CHECK(d->edit.sel_end == 2);
        CHECK(d->edit.cursor == 2);
    }

    TEST_CASE("a text field the application focuses (set_focus) keeps the selection within its own text") {
        menu_frames f;
        std::string long_text = "NOTEPAD.EXE", short_text = "ab";
        bool focus_short = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { nkx::ui::edit(ui, "long", long_text); }
                if (focus_short) {
                    nkx::ui::set_focus(ui, "short");
                }
                nkx_row(ui, 28, 1) { nkx::ui::edit(ui, "short", short_text); }
            }
        };
        f.run(move(0, 0), body);
        f.run(at(nk_vec2(50, 20)), body);
        f.run(press(50, 20), body); // the long field, by the mouse
        f.run(release(50, 20), body);
        nk_window_find(&f.ctx, "W")->edit.sel_start = 0; // all of it selected
        nk_window_find(&f.ctx, "W")->edit.sel_end = 11;
        nk_window_find(&f.ctx, "W")->edit.cursor = 11;
        focus_short = true;
        f.run(move(0, 0), body);
        focus_short = false;
        f.run(move(0, 0), body);
        CHECK(nk_window_find(&f.ctx, "W")->edit.sel_end <= 2);
        CHECK(nk_window_find(&f.ctx, "W")->edit.cursor <= 2);
    }
}

TEST_SUITE("ui::edit_combo") {
    TEST_CASE("an edit_combo first on a grid's next line is its cell, as its field's group is placed") {
        // (a window of a fractional width: the line's offset has a fraction, which nk_widget_bounds would take into
        // the box's width)
        ui_test::menu_frames f;
        std::string text;
        bool measure = true;
        struct nk_rect cell{};
        nkx::widget_result combo{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 301.25f, 300), nkx::window_flags::no_scrollbar) {
                nkx_grid(ui, 28, nkx::ratio(0.3f), nkx::fill) {
                    (void) nkx::ui::edit_combo(ui, "first", text, {"a"});
                    (void) nkx::ui::edit_combo(ui, "second", text, {"a"});
                    if (measure) {
                        cell = test_support::placed_group(ui.ref().native());
                    } else {
                        combo = nkx::ui::edit_combo(ui, "third", text, {"a"});
                    }
                }
            }
        };
        f.run(test_support::no_input, body);
        measure = false;
        f.run(test_support::no_input, body);
        CHECK(combo.bounds.x == cell.x);
        CHECK(combo.bounds.y == cell.y);
        CHECK(combo.bounds.w == cell.w);
    }

    namespace {
        struct history_form {
            std::vector<std::string> items{"calc", "notepad", "write"};
            std::string text;
            int changes = 0;
            void operator()(nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                    nkx_row(ui, 28, 1) {
                        if (nkx::ui::edit_combo(ui, "open", text, items, {.visible_rows = 2})) {
                            ++changes;
                        }
                    }
                }
            }
        };
    }

    TEST_CASE("a click on the button drops the history down; a click on an item puts it in the text") {
        menu_frames f;
        history_form s;
        f.run(move(0, 0), std::ref(s));
        const struct nk_vec2 button{390, 10}; // the default painter's square button, at the right
        f.run(at(button), std::ref(s));
        f.run(press_at(button), std::ref(s));
        f.run(release_at(button), std::ref(s));
        f.run(move(0, 0), std::ref(s));
        const auto notepad = f.where("notepad");
        REQUIRE(notepad.has_value());
        CHECK_FALSE(f.where("write").has_value()); // two rows show
        f.run(at(*notepad), std::ref(s));
        f.run(press_at(*notepad), std::ref(s));
        f.run(release_at(*notepad), std::ref(s));
        f.run(move(0, 0), std::ref(s));
        f.run(move(0, 0), std::ref(s));
        CHECK(s.text == "notepad");
        CHECK(s.changes == 1);
        CHECK_FALSE(f.where("calc").has_value()); // the list is up
    }

    TEST_CASE("keys: typing edits; Down steps into the text; Alt+Down drops it, Down and Enter choose") {
        menu_frames f;
        history_form s;
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::tab); // the field
        f.run(move(0, 0), std::ref(s));
        hit(*f.ui, K::down);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.text == "calc"); // nothing matched: the first
        hit(*f.ui, K::down);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.text == "notepad");
        hit(*f.ui, K::down, {.alt = true});
        f.run(move(0, 0), std::ref(s));
        CHECK(f.ui->wants_escape()); // down, "notepad" highlighted
        hit(*f.ui, K::down);
        f.run(move(0, 0), std::ref(s));
        CHECK(s.text == "notepad"); // the highlight moved, not the text
        hit(*f.ui, K::enter);
        f.run(move(0, 0), std::ref(s));
        f.run(move(0, 0), std::ref(s));
        CHECK(s.text == "write");
        CHECK_FALSE(f.ui->wants_escape());
        // The text field takes typing (Nuklear's keys): the chosen text is selected, typing replaces it
        f.run([](nk_context* ctx) { nk_input_char(ctx, 'x'); }, std::ref(s));
        f.run(move(0, 0), std::ref(s));
        CHECK(s.text == "x");
    }
}

TEST_SUITE("ui::keyboard in any script") {
    TEST_CASE("upper case and mnemonics: Latin, Latin-1, Greek, Cyrillic") {
        using nkx::ui::upper_case;
        CHECK(upper_case(U'q') == U'Q');
        CHECK(upper_case(U'é') == U'É');
        CHECK(upper_case(U'÷') == U'÷');
        CHECK(upper_case(U'ł') == U'Ł');
        CHECK(upper_case(U'ω') == U'Ω');
        CHECK(upper_case(U'ς') == U'Σ');
        CHECK(upper_case(U'п') == U'П');
        CHECK(upper_case(U'ё') == U'Ё');
        CHECK(upper_case(U'7') == U'7');
        CHECK(upper_case(U'ı') == U'I'); // Turkish dotless; the dotted İ stays
        CHECK(upper_case(U'İ') == U'İ');
        CHECK(upper_case(U'ϊ') == U'Ϊ');
        CHECK(upper_case(U'ӏ') == U'Ӏ');
        CHECK(upper_case(U'ĸ') == U'ĸ');
        CHECK(nkx::ui::mnemonic_of("&Программы") == U'П');
        CHECK(nkx::ui::mnemonic_of("Вы&ход") == U'Х');
        CHECK(nkx::ui::mnemonic_of("&File") == U'F');
        CHECK(nkx::ui::mnemonic_of("R&&D") == 0);
        // The scanning rules (§20.2): && is a literal &, the first &X marks X, a trailing & stays
        CHECK(nkx::ui::without_mnemonic("R&&D") == "R&D");
        CHECK(nkx::ui::without_mnemonic("&a&b") == "ab");
        CHECK(nkx::ui::mnemonic_of("&a&b") == U'A');
        CHECK(nkx::ui::without_mnemonic("a&") == "a&");
        CHECK(nkx::ui::mnemonic_of("a&") == 0);
        CHECK(nkx::ui::without_mnemonic("&&&x") == "&x");
        CHECK(nkx::ui::mnemonic_of("&&&x") == U'X');
        CHECK(nkx::ui::mnemonic_of("&\xC3&\xA9") == 0); // a letter broken by a mark: none, wherever it is asked
    }

    TEST_CASE("a Cyrillic mnemonic: Alt+the layout's letter presses the button; the key's Latin letter doesn't") {
        menu_frames f;
        bool exit = false, done = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 2) {
                    done = nkx::ui::button(ui, "&Done") || done;
                    exit = nkx::ui::button(ui, "&Выход") || exit;
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        hit(*f.ui, K::character, {.alt = true}, U'ж'); // a letter no button has
        f.run(move(0, 0), body);
        CHECK_FALSE(exit);
        // A Russian layout's D key: "В", its Latin letter D
        f.ui->key_event(K::character, true, {.alt = true}, U'в', U'D');
        f.ui->key_event(K::character, false, {.alt = true}, U'в', U'D');
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(exit);
        CHECK_FALSE(done);
    }

    TEST_CASE("a Cyrillic menu: Alt+letter opens its title, a letter chooses an item") {
        menu_frames f;
        std::string chosen;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_menu_at(ui, "&Файл", nk_rect(2, 2, 40, 16), {.group = "bar"}) {
                    if (nkx::ui::menu_item(ui, "&Открыть")) chosen = "open";
                    if (nkx::ui::menu_item(ui, "В&ыход")) chosen = "exit";
                }
            }
        };
        const auto step = [&](nkx::ui::modifiers mods, char32_t ch) {
            hit(*f.ui, K::character, mods, ch);
            f.run(move(0, 0), body);
        };
        f.run(move(0, 0), body);
        step({.alt = true}, U'ф');
        CHECK(nkx::ui::is_menu_open(*f.ui, "&Файл", "bar"));
        f.run(move(0, 0), body);
        step({}, U'ы');
        f.run(move(0, 0), body);
        CHECK(chosen == "exit");
    }

    TEST_CASE("a shortcut matches the layout's letter or, on another script's layout, the key's Latin letter") {
        menu_frames f;
        int latin = 0, cyrillic = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                if (nkx::ui::take_key(ui, "Ctrl+O")) ++latin;
                if (nkx::ui::take_key(ui, "Ctrl+Ж")) ++cyrillic;
            }
        };
        f.run(move(0, 0), body);
        f.ui->key_event(K::character, true, {.ctrl = true}, U'щ', U'O'); // Ctrl and the O key, on a Russian layout
        f.ui->key_event(K::character, false, {.ctrl = true}, U'щ', U'O');
        f.run(move(0, 0), body);
        CHECK(latin == 1);
        hit(*f.ui, K::character, {.ctrl = true}, U'ж');
        f.run(move(0, 0), body);
        CHECK(cyrillic == 1);
        CHECK(latin == 1);
    }
}

TEST_SUITE("ui::edit_combo with Nuklear's keys") {
    TEST_CASE("Down steps into the text, all of it selected, though Nuklear's field gets the key too (as from SDL)") {
        menu_frames f;
        std::vector<std::string> items{"calc", "notepad"};
        std::string text;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { nkx::ui::edit_combo(ui, "open", text, items); }
            }
        };
        f.run(move(0, 0), body);
        hit(*f.ui, K::tab);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        // The backend reports the key to the toolkit and to Nuklear alike
        hit(*f.ui, K::down);
        f.run([](nk_context* ctx) {
            nk_input_key(ctx, NK_KEY_DOWN, nk_true);
        }, body);
        f.run([](nk_context* ctx) {
            nk_input_key(ctx, NK_KEY_DOWN, nk_false);
        }, body);
        REQUIRE(text == "calc");
        f.run([](nk_context* ctx) { nk_input_char(ctx, 'x'); }, body);
        f.run(move(0, 0), body);
        CHECK(text == "x"); // the selection replaced, not appended to
    }

    TEST_CASE("key_event of a combination; has_keyboard is the active window's (§26.4)") {
        // Alt alone isn't a shortcut (the keyboard makes it the menu bar's key): not keys
        CHECK_FALSE(nkx::ui::keys::parse("Alt").has_value());
        CHECK_FALSE(nkx::ui::keys::parse("Ctrl+Alt").has_value());
        menu_frames f;
        bool saved = false, a_keys = false, b_keys = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "A", nk_rect(0, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                a_keys = nkx::ui::has_keyboard(ui);
                saved = nkx::ui::take_key(ui, "Ctrl+S") || saved;
            }
            nkx_window(ui, "B", nk_rect(220, 0, 200, 200), nkx::window_flags::no_scrollbar) {
                b_keys = nkx::ui::has_keyboard(ui);
            }
        };
        f.run(move(0, 0), body);
        f.run(press(50, 50), body); // A active
        f.run(release(50, 50), body);
        f.run(move(50, 50), body);
        CHECK(a_keys);
        CHECK_FALSE(b_keys);
        f.ui->key_event("Ctrl+S");
        f.run(move(50, 50), body);
        CHECK(saved);
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("a focused text field keeps the keys it edits from the application's shortcuts (§28.10)") {
        ui_test::menu_frames f;
        std::string text;
        bool focus = true, del = false, ctrl_s = false, plus = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    if (focus) {
                        nkx::ui::set_focus(ui, "t");
                    }
                    (void)nkx::ui::edit(ui, "t", text);
                }
                nkx_row(ui, 28, 1) {
                    (void)nkx::ui::button(ui, "Go");
                }
                del = nkx::ui::take_key(ui, "Del") || del;
                ctrl_s = nkx::ui::take_key(ui, "Ctrl+S") || ctrl_s;
                plus = nkx::ui::take_char(ui, '+') || plus;
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("Del");
        f.ui->key_event("Ctrl+S");
        f.ui->key_event(nkx::ui::key::character, true, {}, U'+');
        f.ui->key_event(nkx::ui::key::character, false, {}, U'+');
        f.run(ui_test::move(0, 0), body);
        CHECK_FALSE(del);  // the field's
        CHECK_FALSE(plus); // the field's
        CHECK(ctrl_s);     // not a key a field edits
        focus = false;
        f.ui->key_event("Tab"); // to the button: no text field has the focus
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("Del");
        f.run(ui_test::move(0, 0), body);
        CHECK(del);
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("a tab's & letter selects it and focuses the bar (§28.11)") {
        ui_test::menu_frames f;
        int current = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                (void)nkx::ui::tab_bar(ui, "tabs", current, {"&One", "&Two", "Th&ree"});
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("Alt+R");
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(current == 2);
        f.ui->key_event("Left"); // the bar has the focus: Left goes to the tab before
        f.run(ui_test::move(0, 0), body);
        CHECK(current == 1);
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("the text field's keys: Ctrl+C is the field's, Alt+Left the application's; a control taking text reads its own (§28.10 review)") {
        ui_test::menu_frames f;
        std::string text;
        bool focus_t = true, copy = false, line_start = false, select_start = false, space = false, alt_left = false, own_back = false, app_back = false;
        bool focus_custom = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    if (focus_t) {
                        nkx::ui::set_focus(ui, "t");
                        focus_t = false;
                    }
                    (void)nkx::ui::edit(ui, "t", text);
                }
                nkx_row(ui, 28, 1) {
                    const struct nk_rect b = nkx::cell(ui).bounds;
                    if (focus_custom) {
                        nkx::ui::set_focus(ui, "hotkey");
                        focus_custom = false;
                    }
                    if (nkx::ui::focusable(ui, "hotkey", b, {.takes_text = true}).focused) {
                        own_back = nkx::ui::take_own_key(ui, nkx::ui::key::backspace) || own_back;
                    }
                }
                copy = nkx::ui::take_key(ui, "Ctrl+C") || copy;
                line_start = nkx::ui::take_key(ui, "Ctrl+B") || line_start;
                select_start = nkx::ui::take_key(ui, "Ctrl+Shift+B") || select_start;
                space = nkx::ui::take_key(ui, "Space") || space;
                alt_left = nkx::ui::take_key(ui, "Alt+Left") || alt_left;
                app_back = nkx::ui::take_key(ui, "Backspace") || app_back;
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("Ctrl+C");
        f.ui->key_event("Ctrl+B");
        f.ui->key_event("Ctrl+Shift+B");
        f.ui->key_event("Space");
        f.ui->key_event("Alt+Left");
        f.run(ui_test::move(0, 0), body);
        CHECK_FALSE(copy);  // the field's: its copy
        CHECK_FALSE(line_start); // the backend's line start, the field's too
        CHECK_FALSE(select_start); // selecting to it: the field's
        CHECK_FALSE(space);      // typed: a space
        CHECK(alt_left);    // a field doesn't edit with it
        focus_custom = true;
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("Backspace");
        f.run(ui_test::move(0, 0), body);
        CHECK(own_back);    // the control's own
        CHECK_FALSE(app_back);
    }

    TEST_CASE("a focused text field that becomes disabled doesn't hold the application's keys back (§28.10 review)") {
        ui_test::menu_frames f;
        std::string text;
        bool focus = true, off = false, del = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    if (focus) {
                        nkx::ui::set_focus(ui, "t");
                        focus = false;
                    }
                    nkx_disabled(ui.ref(), off) {
                        (void)nkx::ui::edit(ui, "t", text);
                    }
                }
                del = nkx::ui::take_key(ui, "Del") || del;
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        off = true;
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("Del");
        f.run(ui_test::move(0, 0), body);
        CHECK(del);
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("one key API: take_key takes a shortcut, a key, or a key and its modifiers; a press matches keys (§29.3)") {
        using nkx::ui::key;
        static_assert(nkx::ui::keys(key::enter).k == key::enter);
        constexpr nkx::ui::keys ctrl_tab{key::tab, {.ctrl = true}};
        static_assert(ctrl_tab.mods.ctrl && !ctrl_tab.mods.shift);
        const nkx::ui::key_press ctrl_s{key::character, {.ctrl = true}, U'S', 0};
        CHECK(ctrl_s.matches("Ctrl+S"));
        CHECK(ctrl_s.matches({key::character, {.ctrl = true}, U's'})); // either case
        CHECK_FALSE(ctrl_s.matches("Ctrl+Shift+S"));                 // exactly its modifiers
        CHECK_FALSE(ctrl_s.matches(key::enter));
        const nkx::ui::key_press zhe{key::character, {.ctrl = true}, U'Ж', U'C'};
        CHECK(zhe.matches(u8"Ctrl+Ж"));
        CHECK(zhe.matches("Ctrl+C")); // the key's Latin letter

        ui_test::menu_frames f;
        int tabbed = 0, entered = 0, saved = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                tabbed += nkx::ui::take_key(ui, {key::tab, {.ctrl = true}}) ? 1 : 0;
                entered += nkx::ui::take_key(ui, key::enter) ? 1 : 0;
                saved += nkx::ui::take_key(ui, "Ctrl+S") ? 1 : 0;
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("Ctrl+Tab");
        f.ui->key_event("Enter");
        f.ui->key_event("Ctrl+S");
        f.ui->key_event("Tab"); // not Ctrl+Tab
        f.run(ui_test::move(0, 0), body);
        CHECK(tabbed == 1);
        CHECK(entered == 1);
        CHECK(saved == 1);
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("has_keyboard(ui, name) at the frame's top level: the window's, not under a modal or a menu (§30.7)") {
        ui_test::menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        nkx::ui::window_state a, b;
        a.bounds = nk_rect(0, 0, 200, 150);
        b.bounds = nk_rect(300, 0, 200, 150);
        bool modal_open = false, a_has = false, b_has = false, modal = false, open_menu = false;
        const auto body = [&](nkx::ui::context& ui) {
            a_has = nkx::ui::has_keyboard(ui, "A"); // before the windows, at the top level
            b_has = nkx::ui::has_keyboard(ui, "B");
            modal = nkx::ui::any_modal_open(ui);
            nkx_ui_window(ui, "A", a) {
                if (open_menu) {
                    nkx::ui::open_menu(ui, "m");
                    open_menu = false;
                }
                nkx_ui_menu_at(ui, "m", nk_rect(10, 40, 20, 20)) { (void)nkx::ui::menu_item(ui, "Item"); }
            }
            nkx_ui_window(ui, "B", b) {}
            nkx_ui_modal(ui, "M", modal_open, {.size = {100, 60}}) {}
        };
        f.run(ui_test::move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "A");
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(a_has);
        CHECK_FALSE(b_has);
        CHECK_FALSE(modal);
        open_menu = true; // a menu open: the window's keys wait
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK_FALSE(a_has);
        f.ui->key_escape();
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(a_has);
        modal_open = true;
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK_FALSE(a_has); // the modal's
        CHECK(modal);
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("step_selection horizontal: Left and Right step too; vertical, they don't (§30.7)") {
        ui_test::menu_frames f;
        int horizontal = 2, vertical = 2;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                (void)nkx::ui::step_selection(ui, horizontal, 10, 4, {.horizontal = true});
                (void)nkx::ui::step_selection(ui, vertical, 10, 4);
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("Right");
        f.run(ui_test::move(0, 0), body);
        CHECK(horizontal == 3);
        CHECK(vertical == 2); // (the first took it)
        f.ui->key_event("Left");
        f.run(ui_test::move(0, 0), body);
        CHECK(horizontal == 2);
        f.ui->key_event("Down");
        f.run(ui_test::move(0, 0), body);
        CHECK(horizontal == 3); // Down steps too
        const auto only_vertical = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                (void)nkx::ui::step_selection(ui, vertical, 10, 4);
            }
        };
        f.ui->key_event("Right");
        f.run(ui_test::move(0, 0), only_vertical);
        CHECK(vertical == 2); // a vertical list leaves Left and Right
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("next_key with a predicate takes what it accepts; the others stay (§30.7)") {
        ui_test::menu_frames f;
        std::optional<nkx::ui::key_press> ctrl_alt, rest;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                ctrl_alt = nkx::ui::next_key(ui, [](const nkx::ui::key_press& p) { return p.mods.ctrl && p.mods.alt; });
                rest = nkx::ui::next_key(ui);
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.ui->key_event("F5");
        f.ui->key_event("Ctrl+Alt+K");
        f.run(ui_test::move(0, 0), body);
        REQUIRE(ctrl_alt.has_value());
        CHECK(ctrl_alt->matches("Ctrl+Alt+K"));
        REQUIRE(rest.has_value());
        CHECK(rest->k == nkx::ui::key::f5); // first pressed, but left for the second
    }
}

TEST_SUITE("ui::keyboard") {
    TEST_CASE("text_focus: the toolkit field with the keyboard, its caret and flags; none while no field has it") {
        menu_frames f;
        std::string text = "hello";
        nkx::edit_result field{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::button(ui, "&Go"); }
                nkx_row(ui, 28, 1) { field = nkx::ui::edit(ui, "name", text); }
            }
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "W");
        f.run(move(0, 0), body);
        CHECK_FALSE(f.ui->text_focus().has_value());

        // Tab to the field: it has the keyboard, and it is the toolkit's text focus
        for (int i = 0; i < 4 && !field.focused; ++i) {
            f.ui->key_event(K::tab, true);
            f.ui->key_event(K::tab, false);
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
        }
        REQUIRE(field.focused);
        REQUIRE(field.caret.has_value());
        const std::optional<nkx::ui::text_focus> focus = f.ui->text_focus();
        REQUIRE(focus.has_value());
        REQUIRE(focus->caret.has_value());
        CHECK(focus->caret->x == doctest::Approx(field.caret->x));
        CHECK(focus->caret->y == doctest::Approx(field.caret->y));
        CHECK(focus->flags == nkx::edit_field);

        // Tab on to the button: no field has the keyboard
        f.ui->key_event(K::tab, true);
        f.ui->key_event(K::tab, false);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(field.focused);
        CHECK_FALSE(f.ui->text_focus().has_value());
    }

    TEST_CASE("text_focus: the field in the window typing reaches; the other window's field let the keyboard go") {
        menu_frames f;
        std::string a = "aaa";
        std::string b = "bbb";
        nkx::edit_result fa{};
        nkx::edit_result fb{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "A", nk_rect(0, 0, 200, 150), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { fa = nkx::ui::edit(ui, "a", a); }
            }
            nkx_window(ui, "B", nk_rect(250, 0, 200, 150), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { fb = nkx::ui::edit(ui, "b", b); }
            }
        };
        const auto click = [&](const nkx::edit_result& r) {
            const struct nk_vec2 mid = nk_vec2(r.bounds.x + r.bounds.w / 2, r.bounds.y + r.bounds.h / 2);
            f.run(press_at(mid), body);
            f.run(release_at(mid), body);
            f.run(at(mid), body);
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        click(fb);
        click(fa); // A on top: B's field lets go, Nuklear keeping a field active in each window otherwise
        f.run([](nk_context* c) { nk_input_unicode(c, 'x'); }, body);
        f.run(move(0, 0), body);
        REQUIRE(a.find('x') != std::string::npos); // typing reaches A's field
        CHECK(b == "bbb");
        REQUIRE(fa.focused);
        CHECK_FALSE(fb.focused);
        const std::optional<nkx::ui::text_focus> focus = f.ui->text_focus();
        REQUIRE(focus.has_value());
        REQUIRE(focus->caret.has_value());
        REQUIRE(fa.caret.has_value());
        CHECK(focus->caret->x == doctest::Approx(fa.caret->x));
        CHECK(focus->caret->y == doctest::Approx(fa.caret->y));
    }

    TEST_CASE("text_focus: an edit_combo's field with the keyboard is the focus, its caret where Nuklear draws it") {
        menu_frames f;
        mark_caret(f.ctx);
        std::string text = "abc";
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::edit_combo(ui, "combo", text, {"one", "two"}); }
            }
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "W");
        f.run(move(0, 0), body);
        CHECK_FALSE(f.ui->text_focus().has_value());
        hit(*f.ui, K::tab);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        // Tabbed to, its text is all selected: Nuklear draws no caret, the insertion point is reported all the same
        REQUIRE(f.ui->text_focus().has_value());
        CHECK(f.ui->text_focus()->caret.has_value());
        CHECK_FALSE(caret_fill(f).has_value());
        f.run(key(NK_KEY_TEXT_END, true), body);
        f.run(key(NK_KEY_TEXT_END, false), body);
        const std::optional<nkx::ui::text_focus> focus = f.ui->text_focus();
        REQUIRE(focus.has_value());
        REQUIRE(focus->caret.has_value());
        const std::optional<struct nk_rect> drawn = caret_fill(f);
        REQUIRE(drawn.has_value());
        CHECK(same_place(*focus->caret, *drawn));
    }

    TEST_CASE("text_focus: none for a number row being typed in, though Nuklear's property edit has the keyboard") {
        menu_frames f;
        int count = 5;
        nkx::widget_result row{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_property_grid(ui, "props", {.height = 200, .name_ratio = 0.4f, .row_height = 24}) {
                    row = nkx::ui::property_row(ui, "Count", count, {0, 100, 1});
                }
            }
        };
        f.run(move(0, 0), body);
        // The number's text, at the right before the arrow (the middle drags)
        const struct nk_vec2 mid = nk_vec2(row.bounds.x + row.bounds.w - 22, row.bounds.y + row.bounds.h / 2);
        f.run(press_at(mid), body);
        f.run(release_at(mid), body);
        f.run([&](nk_context* c) { nk_input_unicode(c, '7'); }, body);
        f.run(move(0, 0), body);
        bool editing = false;
        for (const struct nk_window* w = f.ctx.begin; w != nullptr; w = w->next) {
            editing = editing || w->property.active != 0;
        }
        REQUIRE(editing);
        CHECK_FALSE(f.ui->text_focus().has_value());
    }

    TEST_CASE("text_focus: none for a read-only toolkit field with the keyboard, which still reports its caret") {
        menu_frames f;
        std::string text = "fixed";
        nkx::edit_result field{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    field = nkx::ui::edit(ui, "name", text, {.flags = nkx::edit_field | nkx::edit_flags::read_only});
                }
            }
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "W");
        f.run(move(0, 0), body);
        for (int i = 0; i < 4 && !field.focused; ++i) {
            hit(*f.ui, K::tab);
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
        }
        REQUIRE(field.focused);
        CHECK(field.caret.has_value()); // core reports the caret of a field with the keyboard, read-only or not
        CHECK_FALSE(f.ui->text_focus().has_value());

        // It takes no text, so it keeps no editing keys from the application's shortcuts either
        int homes = 0;
        const auto with_home = [&](nkx::ui::context& ui) {
            body(ui);
            homes += nkx::ui::take_key(ui, "Home") ? 1 : 0;
        };
        hit(*f.ui, K::home);
        f.run(move(0, 0), with_home);
        CHECK(homes == 1);
    }

    TEST_CASE("text_focus: none for a toolkit field disabled while it has the keyboard") {
        menu_frames f;
        std::string text = "name";
        bool off = false;
        nkx::edit_result field{};
        int homes = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) {
                    nkx_disabled(ui, off) {
                        field = nkx::ui::edit(ui, "name", text, {.flags = nkx::edit_field});
                    }
                }
            }
            homes += nkx::ui::take_key(ui, "Home") ? 1 : 0;
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "W");
        f.run(move(0, 0), body);
        for (int i = 0; i < 4 && !field.focused; ++i) {
            hit(*f.ui, K::tab);
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
        }
        REQUIRE(field.focused);
        REQUIRE(f.ui->text_focus().has_value());
        hit(*f.ui, K::home);
        f.run(move(0, 0), body);
        CHECK(homes == 0);                     // the field's
        off = true;
        f.run(move(0, 0), body);
        CHECK_FALSE(f.ui->text_focus().has_value());
        hit(*f.ui, K::home);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(homes == 1);                     // the application's
    }

    TEST_CASE("text_focus: a toolkit field with the keyboard in a core popup of its window; none once it closes") {
        menu_frames f;
        mark_caret(f.ctx);
        std::string text = "abc";
        bool open = true;
        nkx::edit_result field{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::button(ui, "Go"); }
                nkx_popup(ui, open, "P", nkx::rect{10, 40, 300, 150}) {
                    nkx_row(ui, 28, 1) { field = nkx::ui::edit(ui, "in popup", text); }
                }
            }
        };
        f.run(move(0, 0), body);
        nkx::ui::activate_window(*f.ui, "W");
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const struct nk_vec2 mid = nk_vec2(field.bounds.x + field.bounds.w / 2, field.bounds.y + field.bounds.h / 2);
        f.run(press_at(mid), body);
        f.run(release_at(mid), body);
        f.run([&](nk_context* c) { nk_input_unicode(c, 'x'); }, body);
        f.run(move(0, 0), body);
        REQUIRE(text == "abcx"); // it has the keyboard
        REQUIRE(field.caret.has_value());
        const std::optional<nkx::ui::text_focus> focus = f.ui->text_focus();
        REQUIRE(focus.has_value());
        REQUIRE(focus->caret.has_value());
        CHECK(focus->caret->x == doctest::Approx(field.caret->x));
        CHECK(focus->caret->y == doctest::Approx(field.caret->y));
        const std::optional<struct nk_rect> drawn = caret_fill(f);
        REQUIRE(drawn.has_value());
        CHECK(same_place(*focus->caret, *drawn));

        open = false;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(f.ui->text_focus().has_value());
    }
}
