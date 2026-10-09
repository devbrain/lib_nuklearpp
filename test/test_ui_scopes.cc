/**
 * @file test_ui_scopes.cc
 * @brief The toolkit's scopes reject testing a temporary, as core's do (docs/design/toolkit.md §14.1): in
 * `if (nkx::ui::popup(...))` the scope would end before the body runs
 */

#include <doctest/doctest.h>
#include <nuklearpp/ui/ui.hh>

#include <nuklearpp/layout.hh>
#include <nuklearpp/window.hh>

#include <string>
#include <type_traits>

#include "ui_frames.hh"

namespace {
    /// A named scope can be tested; a temporary can't, const or not
    template<typename Scope>
    constexpr bool tests_only_named = std::is_constructible_v<bool, Scope&> &&
                                      std::is_constructible_v<bool, const Scope&> &&
                                      !std::is_constructible_v<bool, Scope&&> &&
                                      !std::is_constructible_v<bool, const Scope&&>;

    static_assert(tests_only_named<nkx::ui::framed_window>);
    static_assert(tests_only_named<nkx::ui::bar_window>);
    static_assert(tests_only_named<nkx::ui::modal>);
    static_assert(tests_only_named<nkx::ui::popup>);
    static_assert(tests_only_named<nkx::ui::menu>);
    static_assert(tests_only_named<nkx::ui::tree_view>);
    static_assert(tests_only_named<nkx::ui::tree_node>);
    static_assert(tests_only_named<nkx::ui::property_grid>);
    static_assert(tests_only_named<nkx::ui::property_section>);
    static_assert(tests_only_named<nkx::ui::pane>);
    static_assert(tests_only_named<nkx::ui::tab_page>);
    static_assert(tests_only_named<nkx::ui::list>);
    static_assert(tests_only_named<nkx::ui::dialog>);
    static_assert(tests_only_named<nkx::ui::bar_menu>);
    static_assert(tests_only_named<nkx::ui::menu_at>);
    static_assert(tests_only_named<nkx::ui::submenu>);
    static_assert(tests_only_named<nkx::ui::context_menu>);

    // Scopes that are always open can't be tested at all
    static_assert(!std::is_constructible_v<bool, nkx::ui::menubar&>);
    static_assert(!std::is_constructible_v<bool, nkx::ui::status_bar&>);
    static_assert(!std::is_constructible_v<bool, nkx::ui::toolbar&>);
    static_assert(!std::is_constructible_v<bool, nkx::ui::splitter&>);
    static_assert(!std::is_constructible_v<bool, nkx::ui::frame_scope&>);
    static_assert(!std::is_constructible_v<bool, nkx::ui::theme_override&>);
}

TEST_SUITE("ui::scopes") {
    TEST_CASE("the scope types without macros or tags: a dialog, a menu title at a rectangle, its submenu") {
        ui_test::menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool open = true, dialog_built = false;
        std::string chosen;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                if (auto file = nkx::ui::menu_at(ui, "&File", {2, 2, 40, 16}, {.group = "bar"})) {
                    if (nkx::ui::menu_item(ui, "&Open")) chosen = "open";
                    if (auto recent = nkx::ui::submenu(ui, "&Recent")) {
                        if (nkx::ui::menu_item(ui, "&1 a.txt")) chosen = "a";
                    }
                }
                nkx_ui_status_bar(ui) { nkx::ui::status_section(ui, "Ready"); }
            }
            if (open) {
                if (auto d = nkx::ui::dialog(ui, "D", open, {.size = {200, 100}, .title = "D",
                                                            .position = nk_vec2(300, 200)})) {
                    dialog_built = true;
                }
            }
        };
        f.run(ui_test::move(0, 0), body);
        CHECK(dialog_built);
        CHECK(f.where("Ready").has_value());
        open = false;
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::press(20, 10), body); // the File title
        f.run(ui_test::release(20, 10), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(nkx::ui::is_menu_open(*f.ui, "&File", "bar"));
        CHECK(f.where("Recent").has_value());
    }

    TEST_CASE("a dialog is a dialog, not a plain modal: Escape is its cancel, and it stays open") {
        ui_test::menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool open = true, escaped = false;
        const auto body = [&](nkx::ui::context& ui) {
            if (auto d = nkx::ui::dialog(ui, "D", open, {.size = {200, 100}, .title = "D"})) {
                escaped = nkx::ui::dialog_escape(ui) || escaped;
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.ui->key_escape();
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(escaped);
        CHECK(open); // the application closes a dialog (a plain modal closes itself on Escape)
    }

    TEST_CASE("a menu bar title and a context menu by their types") {
        ui_test::menu_frames f;
        std::string chosen;
        bool context_built = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_menubar(ui) {
                    if (auto edit = nkx::ui::bar_menu(ui, "&Edit")) {
                        if (nkx::ui::menu_item(ui, "&Undo")) chosen = "undo";
                    }
                }
                if (auto row = nkx::ui::context_menu(ui, "row", {0, 100, 400, 20})) {
                    context_built = true;
                    (void)nkx::ui::menu_item(ui, "&Delete");
                }
            }
        };
        f.run(ui_test::move(0, 0), body);
        const auto edit = f.where("Edit");
        REQUIRE(edit.has_value());
        f.run(ui_test::press_at(*edit), body);
        f.run(ui_test::release_at(*edit), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(f.where("Undo").has_value());
        f.ui->key_escape();
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::button(NK_BUTTON_RIGHT, 50, 110, true), body);
        f.run(ui_test::button(NK_BUTTON_RIGHT, 50, 110, false), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(context_built);
    }
}

TEST_SUITE("ui::scopes") {
    TEST_CASE("one Escape answers once: dialog_escape uses it up, dialog_buttons' cancel doesn't see it too (§29.8)") {
        ui_test::menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 600, 400));
        bool open = true;
        int escapes = 0, cancels = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_dialog(ui, "D", open, {.size = {300, 120}, .title = "D"}) {
                escapes += nkx::ui::dialog_escape(ui) ? 1 : 0;
                escapes += nkx::ui::dialog_escape(ui) ? 1 : 0; // used up
                if (nkx::ui::dialog_buttons(ui, {"OK", "Cancel"}, {.default_index = 0, .cancel_index = 1}) == 1) {
                    ++cancels;
                }
            }
        };
        f.run(ui_test::move(0, 0), body);
        f.ui->key_escape();
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(escapes == 1);
        CHECK(cancels == 0);
    }
}
