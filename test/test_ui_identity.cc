/**
 * @file test_ui_identity.cc
 * @brief Identities (docs/design/toolkit.md §19.3, §19.4): each widget kind keeps its state apart, so one name serves
 * a list, a tree, a splitter, a property grid, a tab bar and the application's own state at once; an identity scope
 * keeps equal labels and names apart; shortcut keys are checked when compiled (§19.5)
 */

#include <doctest/doctest.h>
#include <nuklearpp/layout.hh>
#include <nuklearpp/ui/ui.hh>
#include <nuklearpp/window.hh>

#include <string>
#include <vector>

#include "ui_frames.hh"

using namespace ui_test;

namespace {
    using nkx::ui::key;
    using nkx::ui::keys;
    // Shortcut keys (§19.5): a literal is checked when compiled (`shortcut(ui, "Crtl+O")` doesn't compile); a string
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
            nkx_window(ui, "W", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                tab = nkx::ui::tab_bar(ui, "files", labels);
                nkx_ui_list(ui, "files", 3, {.height = 60, .columns = {{"Name", 0}}}) {
                    for (const int i : nkx::ui::visible_rows(ui)) {
                        (void)nkx::ui::list_row(ui, i, {"row" + std::to_string(i)});
                    }
                }
                nkx_ui_tree(ui, "files", {.height = 60, .row_height = 20}) {
                    nkx_ui_tree_node(ui, "leaf", {.leaf = true}) {}
                }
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
                    nkx_row(ui, 28, 1) { (void)nkx::ui::checkbox(ui, "&Bold", bold_a); }
                }
                nkx_ui_id_scope(ui, "title") {
                    nkx_row(ui, 28, 1) { (void)nkx::ui::checkbox(ui, "&Bold", bold_b); }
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
                    (void)nkx::ui::list_row(ui, i, {"row" + std::to_string(i)});
                }
            }
        };
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                nkx_ui_id_scope(ui, nkx::ui::id{1}) {
                    list(ui);
                    nkx::ui::list_state_of(ui, "files").selection = {1};
                    a = nkx::ui::list_state_of(ui, "files").selection;
                }
                nkx_ui_id_scope(ui, nkx::ui::id{2}) {
                    list(ui);
                    b = nkx::ui::list_state_of(ui, "files").selection;
                    nkx_row(ui, 28, 1) { pressed += nkx::ui::button(ui, "OK") ? 1 : 0; }
                    if (focus_now) {
                        nkx::ui::set_focus(ui, nkx::ui::focus_id(ui, "OK"));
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
                    (void)nkx::ui::list_row(ui, i, {"row" + std::to_string(i)});
                }
            }
        };
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 400), nkx::window_flags::no_scrollbar) {
                nkx_ui_id_scope(ui, nkx::ui::id{1}) {
                    area_a = nkx::next_widget_bounds(ui);
                    list(ui, first_a);
                }
                nkx_ui_id_scope(ui, nkx::ui::id{2}) { list(ui, first_b); }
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
}
