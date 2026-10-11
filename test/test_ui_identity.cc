/**
 * @file test_ui_identity.cc
 * @brief Identities (docs/design/toolkit.md §19.3, §19.4): each widget kind keeps its state apart, so one name serves
 * a list, a tree, a splitter, a property grid, a tab bar and the application's own state at once; an identity scope
 * keeps equal labels and names apart; shortcut keys are checked when compiled (§19.5)
 */

#include <cstddef>
#include <doctest/doctest.h>
#include <nuklearpp/layout.hh>
#include <nuklearpp/ui/ui.hh>
#include <nuklearpp/window.hh>

#include <string>
#include <type_traits>
#include <vector>

#include "ui_frames.hh"

using namespace ui_test;

namespace {
    using nkx::ui::key;
    using nkx::ui::keys;
    // Shortcut keys (§19.5): a literal is checked when compiled (`take_key(ui, "Crtl+O")` doesn't compile); a string
    // known at run time is parsed into an optional
    static_assert(keys::parse("Ctrl+O")->k == key::character && keys::parse("Ctrl+O")->ch == U'O' &&
                  keys::parse("Ctrl+O")->mods.ctrl && !keys::parse("Ctrl+O")->mods.shift);
    static_assert(keys::parse("ctrl+shift+z")->ch == U'Z' && keys::parse("ctrl+shift+z")->mods.shift);
    static_assert(keys::parse("Alt+Enter")->k == key::enter && keys::parse("Alt+Enter")->mods.alt);
    static_assert(keys::parse("F12")->k == key::f12 && keys::parse("Del")->k == key::del);
    static_assert(keys::parse("+")->ch == U'+' && keys::parse("Ctrl++")->ch == U'+');
    static_assert(keys::parse("Ctrl+\u0416")->ch == U'\u0416'); // a letter of another script
    static_assert(!keys::parse("Crtl+O") && !keys::parse("F13") && !keys::parse("F0") && !keys::parse("Ctrl+"));
    static_assert(!keys::parse("Ctrl+Ctrl+X") && !keys::parse("O+P") && !keys::parse("O+Ctrl") && !keys::parse(""));
    static_assert(!keys::parse("Ctrl") && !keys::parse("Home key"));
    static_assert(!keys::parse("F99999999999") && !keys::parse("F1x") && !keys::parse("\xC1\xA1"));
    static_assert(!keys::parse("Ctrl+\xED\xA0\x80") && !keys::parse("\xF5\x80\x80\x80") && !keys::parse("Ctrl+\t"));
    static_assert(keys::parse("Ctrl+ ")->k == key::space && keys::parse("Ctrl+Space")->k == key::space);
    static_assert(keys::parse("RETURN")->k == key::enter && keys::parse("pgDn")->k == key::page_down);
    static_assert(keys::parse("Shift++")->ch == U'+' && keys::parse("Shift++")->mods.shift);
    constexpr keys checked = "Shift+F5"; // compiled: the literal is checked here
    constexpr keys cyrillic = u8"Ctrl+\u0416"; // a UTF-8 literal, whatever the execution character set
    static_assert(cyrillic.ch == U'\u0416' && cyrillic.mods.ctrl);
    static_assert(checked.k == key::f5 && checked.mods.shift);
}

TEST_SUITE("ui::identity") {
    TEST_CASE("one name, many kinds: each keeps its own state (§19.3)") {
        menu_frames f;
        const std::vector<std::string> labels{"General", "Display"};
        int tab = -1, mine = -1;
        bool tree_ok = false;
        const auto body = [&](nkx::ui::context& ui) {
            // (one window each: a window's focus targets are one namespace, §32.2; the states are the context's)
            nkx_window(ui, "T", nk_rect(400, 0, 200, 100), nkx::window_flags::no_scrollbar) {
                tab = nkx::ui::tab_bar(ui, "files", labels);
            }
            nkx_window(ui, "L", nk_rect(400, 100, 200, 100), nkx::window_flags::no_scrollbar) {
                nkx_ui_list(ui, "files", 3, {.height = 60, .columns = {{"Name", 0}}}) {
                    for (const int i : nkx::ui::visible_rows(ui)) {
                        nkx::ui::list_row(ui, i, {"row" + std::to_string(i)});
                    }
                }
            }
            nkx_window(ui, "R", nk_rect(400, 200, 200, 100), nkx::window_flags::no_scrollbar) {
                nkx_ui_tree(ui, "files", {.height = 60, .row_height = 20}) {
                    nkx_ui_tree_node(ui, "leaf", {.leaf = true}) {}
                }
            }
            nkx_window(ui, "W", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                nkx_ui_splitter(ui, "files", {.height = 40}) {
                    nkx_ui_pane(ui) {}
                    nkx_ui_pane(ui) {}
                }
                nkx_ui_property_grid(ui, "files", {.height = 40}) {}
                nkx::ui::list_state_of(ui, "files").selection = {2};
                nkx::ui::tree_state_of(ui, "files").selected = 7;
                nkx::ui::property_grid_state_of(ui, "files").closed.insert(5);
                mine = ++ui.state<int>("files"); // the application's own, by the same name
                tree_ok = nkx::ui::tree_state_of(ui, "files").selected == 7 &&
                          nkx::ui::list_state_of(ui, "files").selection == std::vector<int>{2} &&
                          nkx::ui::property_grid_state_of(ui, "files").closed.contains(5);
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(tree_ok);
        CHECK(mine == 3);  // counted on, not reset by a widget's state of another type
        CHECK(tab == 0);   // the tab bar's own int, not the application's counter
    }

    TEST_CASE("equal labels in two identity scopes are two controls: one focus, one toggle (§19.4)") {
        menu_frames f;
        bool bold_a = false, bold_b = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_id_scope(ui, "font") {
                    nkx_row(ui, 28, 1) { nkx::ui::checkbox(ui, "&Bold", bold_a); }
                }
                nkx_ui_id_scope(ui, "title") {
                    nkx_row(ui, 28, 1) { nkx::ui::checkbox(ui, "&Bold", bold_b); }
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(press(150, 250), body);
        f.run(release(150, 250), body);
        f.ui->key_event(nkx::ui::key::tab, true);
        f.ui->key_event(nkx::ui::key::tab, false);
        f.run(move(0, 0), body); // the first
        f.ui->key_event(nkx::ui::key::tab, true);
        f.ui->key_event(nkx::ui::key::tab, false);
        f.run(move(0, 0), body); // the second: a stop of its own
        f.ui->key_event(nkx::ui::key::space, true);
        f.ui->key_event(nkx::ui::key::space, false);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK_FALSE(bold_a);
        CHECK(bold_b);
    }

    TEST_CASE("equal names in two identity scopes are two lists; set_focus inside a scope finds its control (§19.4)") {
        menu_frames f;
        std::vector<int> a, b;
        bool focus_now = false;
        int pressed = 0;
        const auto list = [](nkx::ui::context& ui) {
            nkx_ui_list(ui, "files", 3, {.height = 60, .columns = {{"Name", 0}}}) {
                for (const int i : nkx::ui::visible_rows(ui)) {
                    nkx::ui::list_row(ui, i, {"row" + std::to_string(i)});
                }
            }
        };
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                nkx_ui_id_scope(ui, nkx::id{1}) {
                    list(ui);
                    nkx::ui::list_state_of(ui, "files").selection = {1};
                    a = nkx::ui::list_state_of(ui, "files").selection;
                }
                nkx_ui_id_scope(ui, nkx::id{2}) {
                    list(ui);
                    b = nkx::ui::list_state_of(ui, "files").selection;
                    nkx_row(ui, 28, 1) { pressed += nkx::ui::button(ui, "OK") ? 1 : 0; }
                    if (focus_now) {
                        nkx::ui::set_focus(ui, "OK");
                        focus_now = false;
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(a == std::vector<int>{1});
        CHECK(b.empty());
        f.run(press(350, 380), body);
        f.run(release(350, 380), body);
        focus_now = true;
        f.run(move(0, 0), body);
        f.ui->key_event(nkx::ui::key::space, true);
        f.ui->key_event(nkx::ui::key::space, false);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(pressed == 1);
    }

    TEST_CASE("equal names in two identity scopes scroll apart: Nuklear's groups are told apart too (§19.4)") {
        menu_frames f;
        int first_a = -1, first_b = -1;
        struct nk_rect area_a{};
        const auto list = [](nkx::ui::context& ui, int& first) {
            first = -1;
            nkx_ui_list(ui, "files", 40, {.height = 80, .columns = {{"Name", 0}}}) {
                for (const int i : nkx::ui::visible_rows(ui)) {
                    if (first < 0) first = i;
                    nkx::ui::list_row(ui, i, {"row" + std::to_string(i)});
                }
            }
        };
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                nkx_ui_id_scope(ui, nkx::id{1}) {
                    area_a = nkx::next_widget_bounds(ui);
                    list(ui, first_a);
                }
                nkx_ui_id_scope(ui, nkx::id{2}) { list(ui, first_b); }
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const auto row0 = f.where("row0"); // list A's (drawn first)
        REQUIRE(row0.has_value());
        f.run(at(*row0), body);
        f.run(press_at(*row0), body);
        f.run(release_at(*row0), body);
        f.ui->key_event(nkx::ui::key::end, true);
        f.ui->key_event(nkx::ui::key::end, false); // the last row, scrolled into view
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(first_a > 0); // scrolled
        CHECK(first_b == 0);
    }

    TEST_CASE("every stateful widget's kept state can be reached: splitter, tab bar, icon view, modal (§21.2)") {
        menu_frames f;
        const std::vector<std::string> labels{"General", "Display"};
        std::vector<nkx::ui::icon_item> items{{.title = "A", .position = nk_vec2(10, 10)},
                                              {.title = "B", .position = nk_vec2(150, 10)}};
        int tab = -1, selected = -2;
        float first = 0, second = 0;
        bool open = false, move_it = false; // the modal last: it would block the window
        struct nk_rect icon_a{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                nkx::ui::tab_state_of(ui, "tabs") = 1; // set from outside the bar
                tab = nkx::ui::tab_bar(ui, "tabs", labels);
                nkx::ui::splitter_state_of(ui, "split").ratio = 0.25f; // the splitter lays its panes out by it
                nkx_ui_splitter(ui, "split", {.height = 60}) {
                    nkx_ui_pane(ui) { first = nk_window_get_content_region(ui.native()).w; }
                    nkx_ui_pane(ui) { second = nk_window_get_content_region(ui.native()).w; }
                }
                nkx::ui::icon_view(ui, "icons", items, nk_rect(0, 200, 300, 100),
                                         {.arrangement = nkx::ui::icon_arrangement::positioned,
                                          .icon_offset = {0, 0}, .scrollbars = false});
                icon_a = nkx::ui::icon_view_state_of(ui, "icons").icon_rect(0);
                selected = nkx::ui::icon_view_state_of(ui, "icons").selected;
            }
            if (move_it) {
                nkx::ui::modal_state_of(ui, "M").bounds.x = 50; // moved while open
                move_it = false;
            }
            nkx_ui_modal(ui, "M", open, {.size = {100, 60}, .position = nk_vec2(10, 300)}) {}
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(tab == 1);
        CHECK(first * 2 < second); // a quarter and three quarters, not the default halves
        f.run(move(icon_a.x + 4, icon_a.y + 4), body);
        f.run(press(icon_a.x + 4, icon_a.y + 4), body); // the kept view takes the click: its state is the one asked
        f.run(release(icon_a.x + 4, icon_a.y + 4), body);
        f.run(move(0, 0), body);
        CHECK(selected == 0);
        open = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        move_it = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        const struct nk_window* m = nk_window_find(&f.ctx, "M");
        REQUIRE(m != nullptr);
        CHECK(m->bounds.x == doctest::Approx(50));
    }

    TEST_CASE("one identity type: a name or a key; a named one is the name's own (§25.7)") {
        static_assert(nkx::id{"ok"}.value == nkx::id{std::string_view("ok")}.value);
        static_assert(nkx::id{7}.value == 7);
        static_assert(!std::is_convertible_v<bool, nkx::id>);
        static_assert(nkx::id{}.empty());
        menu_frames f;
        bool first = false, second = false, focus_now = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 24, 2) {
                    // Two buttons of one label, told apart by an integer key and a name
                    if (nkx::ui::button(ui, "Go", {.identity = 1})) first = true;
                    if (nkx::ui::button(ui, "Go", {.identity = "second"})) second = true;
                }
                if (focus_now) {
                    nkx::ui::set_focus(ui, "second"); // the name is the button's identity
                    focus_now = false;
                }
                ui.state<int>(nkx::id{"count"}) = 3;
                CHECK(ui.state<int>("count") == 3); // the same state as by its name
            }
        };
        f.run(move(0, 0), body);
        focus_now = true;
        f.run(move(0, 0), body);
        f.ui->key_event(nkx::ui::key::space, true);
        f.ui->key_event(nkx::ui::key::space, false);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(second);
        CHECK_FALSE(first);
    }

    TEST_CASE("identity 0 is a key like any other; a character or nullptr isn't an identity (§25 review)") {
        static_assert(!std::is_convertible_v<char, nkx::id>);
        static_assert(!std::is_convertible_v<std::nullptr_t, nkx::id>);
        static_assert(nkx::id{0}.given && !nkx::id{}.given);
        menu_frames f;
        int clicked = -1;
        bool focus_now = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 24, 2) {
                    for (int i = 0; i < 2; ++i) {
                        if (nkx::ui::button(ui, "Go", {.identity = i})) clicked = i; // row 0 included
                    }
                }
                if (focus_now) {
                    nkx::ui::set_focus(ui, "Go"); // the label's identity: no button has it
                    focus_now = false;
                }
            }
        };
        f.run(move(0, 0), body);
        f.ui->key_event(nkx::ui::key::tab, true);
        f.ui->key_event(nkx::ui::key::tab, false);
        f.run(move(0, 0), body);
        f.ui->key_event(nkx::ui::key::space, true);
        f.ui->key_event(nkx::ui::key::space, false);
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(clicked == 0); // the first Tab stop is row 0's own
    }
}

TEST_SUITE("ui::identity") {
    TEST_CASE("set_focus takes an identity: a row's key, a label as written, scoped as the control's (§28.14)") {
        menu_frames f;
        int clicked = -1;
        bool ok = false;
        nkx::id focus_now{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_ui_id_scope(ui, "rows") {
                    nkx_row(ui, 24, 3) {
                        for (int i = 0; i < 3; ++i) {
                            if (nkx::ui::button(ui, "Go", {.identity = i})) clicked = i;
                        }
                    }
                    nkx_row(ui, 24, 1) {
                        if (nkx::ui::button(ui, "&OK")) ok = true;
                    }
                    if (!focus_now.empty()) {
                        nkx::ui::set_focus(ui, focus_now);
                        focus_now = {};
                    }
                }
            }
        };
        const auto press_space = [&] {
            f.ui->key_event(nkx::ui::key::space, true);
            f.ui->key_event(nkx::ui::key::space, false);
            f.run(move(0, 0), body);
            f.run(move(0, 0), body);
        };
        f.run(move(0, 0), body);
        focus_now = 2;
        f.run(move(0, 0), body);
        press_space();
        CHECK(clicked == 2);
        CHECK_FALSE(ok);
        focus_now = "&OK";
        f.run(move(0, 0), body);
        press_space();
        CHECK(ok);
        CHECK(clicked == 2);
    }

    TEST_CASE("a custom focusable in a scope is focused by the same identity: both scope it (§28.14)") {
        menu_frames f;
        bool focus_now = false, focused = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                nkx_ui_id_scope(ui, "part") {
                    (void)nkx::ui::focusable(ui, "first", {10, 40, 50, 20});
                    focused = nkx::ui::focusable(ui, 7, {70, 40, 50, 20}).focused;
                    if (focus_now) {
                        nkx::ui::set_focus(ui, 7);
                        focus_now = false;
                    }
                }
            }
        };
        f.run(move(0, 0), body);
        focus_now = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(focused);
    }
}

TEST_SUITE("ui::identity") {
    TEST_CASE("widget names are identities: an integer names a field, a string is the name's identity (§29.2)") {
        menu_frames f;
        std::vector<std::string> texts{"a", "b"};
        bool same_list = false, same_kept = false;
        bool focused[2]{};
        bool focus_second = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 300, 200), nkx::window_flags::no_scrollbar) {
                if (focus_second) {
                    nkx::ui::set_focus(ui, std::size_t{1});
                    focus_second = false;
                }
                for (std::size_t i = 0; i < texts.size(); ++i) {
                    nkx_row(ui, 24, 1) {
                        focused[i] = nkx::ui::edit(ui, i, texts[i]).focused; // a row's key names its field
                    }
                }
                same_list = &nkx::ui::list_state_of(ui, "files") == &nkx::ui::list_state_of(ui, nkx::id{"files"});
                same_kept = &nkx::ui::list_state_of(ui, 7) != &nkx::ui::list_state_of(ui, 8);
                ui.keep<int>(nkx::id{3}) = 9;
            }
        };
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(same_list);
        CHECK(same_kept);
        CHECK(f.ui->keep<int>(3) == 9);
        f.ui->forget(3);
        CHECK(f.ui->keep<int>(3) == 0);
        // The second field, focused by its key
        focus_second = true;
        f.run(move(0, 0), body);
        f.run(move(0, 0), body);
        CHECK(focused[1]);
        CHECK_FALSE(focused[0]);
    }
}
