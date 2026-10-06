/**
 * @file test_ui_results.cc
 * @brief Toolkit controls return core's results (docs/design/toolkit.md §15.6): a button's bounds and hover, a
 * check box's change, a combo box's hover, a label's cell, as core's widgets report them
 */

#include <doctest/doctest.h>
#include <nuklearpp/layout.hh>
#include <nuklearpp/style.hh>
#include <nuklearpp/ui/ui.hh>
#include <nuklearpp/window.hh>

#include <string>
#include <type_traits>
#include <vector>

#include "ui_frames.hh"

namespace {
    // Core's result types, tested as bool only explicitly
    static_assert(std::is_same_v<decltype(nkx::ui::button(std::declval<nkx::ui::context&>(), "x")), nkx::button_result>);
    static_assert(std::is_same_v<decltype(nkx::ui::label(std::declval<nkx::ui::context&>(), "x")),
                                 nkx::display_result>);
    static_assert(!std::is_convertible_v<nkx::button_result, bool>);
    using ui_ref = nkx::ui::context&;
    static_assert(std::is_same_v<decltype(nkx::ui::checkbox(std::declval<ui_ref>(), "x", std::declval<bool&>())),
                                 nkx::widget_result>);
    static_assert(std::is_same_v<decltype(nkx::ui::radio(std::declval<ui_ref>(), "x", std::declval<int&>(), 1)),
                                 nkx::widget_result>);
    static_assert(std::is_same_v<decltype(nkx::ui::combo_box(std::declval<ui_ref>(), "c", {"a"},
                                                             std::declval<int&>())),
                                 nkx::widget_result>);
    static_assert(std::is_same_v<decltype(nkx::ui::edit_combo(std::declval<ui_ref>(), "c", {"a"},
                                                              std::declval<std::string&>())),
                                 nkx::widget_result>);
}

TEST_SUITE("ui::results") {
    TEST_CASE("a button, a check box, a combo box and a label report their cell and the mouse over them") {
        ui_test::menu_frames f;
        nkx::button_result button{};
        nkx::widget_result check{}, combo{};
        nkx::display_result shown{};
        bool value = false;
        int kind = 0;
        const std::vector<std::string> kinds{"A", "B"};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { button = nkx::ui::button(ui, "&Go"); }
                nkx_row(ui, 28, 1) { check = nkx::ui::checkbox(ui, "&Wrap", value); }
                nkx_row(ui, 28, 1) { combo = nkx::ui::combo_box(ui, "kind", kinds, kind); }
                nkx_row(ui, 28, 1) { shown = nkx::ui::label(ui, "&Name:"); }
            }
        };
        f.run(ui_test::move(0, 0), body);
        REQUIRE(button.bounds.w > 0);
        REQUIRE(combo.bounds.w > 0);
        REQUIRE(shown.bounds.w > 0);
        CHECK_FALSE(button.hovered);
        const auto centre = [](struct nk_rect r) { return nk_vec2(r.x + r.w / 2, r.y + r.h / 2); };
        f.run(ui_test::at(centre(button.bounds)), body);
        CHECK(button.hovered);
        CHECK(button.entered);
        f.run(ui_test::at(centre(combo.bounds)), body);
        CHECK(combo.hovered);
        CHECK(combo.entered);
        CHECK_FALSE(button.hovered);
        f.run(ui_test::at(centre(shown.bounds)), body);
        CHECK(shown.hovered);
        CHECK(combo.left);
        // A press on the check box: changed, as before
        const struct nk_vec2 box = nk_vec2(check.bounds.x + 6, check.bounds.y + check.bounds.h / 2);
        f.run(ui_test::at(box), body);
        f.run(ui_test::press_at(box), body);
        f.run(ui_test::release_at(box), body);
        CHECK(value);
        CHECK(static_cast<bool>(check) == check.changed);
    }

    TEST_CASE("a combo box under another window reports no hover, as a core button doesn't; a disabled label does") {
        ui_test::menu_frames f;
        nkx::widget_result combo{};
        nkx::display_result grayed{};
        int kind = 0;
        const std::vector<std::string> kinds{"A", "B"};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { combo = nkx::ui::combo_box(ui, "kind", kinds, kind); }
                nkx_disabled(ui) {
                    nkx_row(ui, 28, 1) { grayed = nkx::ui::label(ui, "Why not?"); }
                }
            }
            nkx_window(ui, "Above", nk_rect(0, 0, 400, 20), nkx::window_flags::no_scrollbar) {}
        };
        f.run(ui_test::move(0, 0), body);
        REQUIRE(combo.bounds.h > 0);
        const struct nk_vec2 under = nk_vec2(combo.bounds.x + 20, combo.bounds.y + 4); // inside "Above" too
        REQUIRE(under.y < 20);
        f.run(ui_test::at(under), body);
        CHECK_FALSE(combo.hovered);
        f.run(ui_test::at(nk_vec2(grayed.bounds.x + 4, grayed.bounds.y + grayed.bounds.h / 2)), body);
        CHECK(grayed.hovered);
    }

    TEST_CASE("covering works for a window whose name is longer than Nuklear keeps") {
        ui_test::menu_frames f;
        nkx::widget_result combo{};
        int kind = 0;
        const std::vector<std::string> kinds{"A", "B"};
        const std::string long_name(80, 'W');
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, long_name, nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_row(ui, 28, 1) { combo = nkx::ui::combo_box(ui, "kind", kinds, kind); }
            }
            nkx_window(ui, "Above", nk_rect(0, 0, 400, 20), nkx::window_flags::no_scrollbar) {}
        };
        f.run(ui_test::move(0, 0), body);
        const struct nk_vec2 under = nk_vec2(combo.bounds.x + 20, combo.bounds.y + 4);
        REQUIRE(under.y < 20);
        f.run(ui_test::at(under), body);
        CHECK_FALSE(combo.hovered);
        f.run(ui_test::press_at(under), body);
        f.run(ui_test::release_at(under), body);
        f.run(ui_test::move(0, 0), body);
        CHECK_FALSE(f.where("B").has_value()); // the press was the window's above: no list dropped down
    }
}
