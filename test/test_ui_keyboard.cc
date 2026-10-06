/**
 * @file test_ui_keyboard.cc
 * @brief Unit tests for the toolkit's keyboard: focus, Tab order, Space and Enter, mnemonics, shortcuts
 */

#include <doctest/doctest.h>
#include <nuklearpp/layout.hh>
#include <nuklearpp/window.hh>

#include <string>
#include <vector>

#include "ui_frames.hh"

using namespace ui_test;
using K = nkx::ui::key;

namespace {
    void hit(nkx::ui::context& ui, K k, nkx::ui::modifiers mods = {}, char ch = 0) {
        ui.key_event(k, true, mods, ch);
        ui.key_event(k, false, mods, ch);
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
                    (void)nkx::ui::checkbox(ui, "&Check", check);
                }
            }
        }
    };
}

TEST_SUITE("ui::keyboard") {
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
            if (nkx::ui::shortcut(ui, "Ctrl+O")) ++opened;
            if (nkx::ui::shortcut(ui, "Ctrl+O")) ++opened; // used up by the first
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
            nkx_ui_dialog(ui, open, "D", {.size = {300, 120}}) {
                if (const int b = nkx::ui::dialog_buttons(ui, {"&OK", "&Cancel"}, {.default_index = 0, .cancel_index = 1});
                    b >= 0) {
                    pressed = b;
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
            nkx_ui_dialog(ui, open, "D", {.size = {300, 120}}) {
                if (const int b = nkx::ui::dialog_buttons(ui, {"&OK", "&Cancel"}, {.default_index = 0, .cancel_index = 1});
                    b >= 0) {
                    pressed = b;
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
                nkx_ui_list(ui, files, "files", 500, {.height = 200, .multi = true}) {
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
        const auto step = [&](K k, nkx::ui::modifiers mods = {}, char ch = 0) {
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

TEST_SUITE("ui::combo_box") {
    namespace {
        struct combo_form {
            std::vector<std::string> items{"Accessories", "Games", "Main", "StartUp"};
            int selected = 0;
            int changes = 0;
            void operator()(nkx::ui::context& ui) {
                nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                    nkx_row(ui, 28, 1) {
                        if (nkx::ui::combo_box(ui, "groups", items, selected, {.visible_rows = 3})) {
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
            nkx_ui_dialog(ui, open, "D", {.size = {300, 140}}) {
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
            nkx_ui_dialog(ui, open, "D", {.size = {300, 160}}) {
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

    TEST_CASE("a text field the application focuses keeps the selection within its own text") {
        menu_frames f;
        std::string long_text = "NOTEPAD.EXE", short_text = "ab";
        bool focus_short = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { (void)nkx::ui::edit(ui, "long", long_text); }
                nkx_row(ui, 28, 1) { (void)nkx::ui::edit(ui, "short", short_text, {.focus = focus_short}); }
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
