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
    static_assert(std::is_same_v<decltype(nkx::ui::combo_box(std::declval<ui_ref>(), "c", std::declval<int&>(),
                                                             {"a"})),
                                 nkx::widget_result>);
    static_assert(std::is_same_v<decltype(nkx::ui::edit_combo(std::declval<ui_ref>(), "c", std::declval<std::string&>(),
                                                              {"a"})),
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
                nkx_row(ui, 28, 1) { combo = nkx::ui::combo_box(ui, "kind", kind, kinds); }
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
        CHECK(combo.exited);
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
                nkx_row(ui, 28, 1) { combo = nkx::ui::combo_box(ui, "kind", kind, kinds); }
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
                nkx_row(ui, 28, 1) { combo = nkx::ui::combo_box(ui, "kind", kind, kinds); }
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

    TEST_CASE("a tool button reports as a push button does; a property row tests as changed and has its bounds (§21.4)") {
        ui_test::menu_frames f;
        nkx::button_result tool{};
        nkx::widget_result row{};
        int width = 100;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_toolbar(ui) { tool = nkx::ui::tool_button(ui, "Save"); }
                nkx_ui_property_grid(ui, "props", {.height = 100, .name_ratio = 0.4f, .row_height = 24}) {
                    row = nkx::ui::property_row(ui, "Width", width, {0, 4096, 1});
                }
            }
        };
        f.run(ui_test::move(0, 0), body);
        REQUIRE(tool.bounds.w > 0);
        const struct nk_vec2 p = nk_vec2(tool.bounds.x + 4, tool.bounds.y + 4);
        f.run(ui_test::at(p), body);
        CHECK(tool.hovered);
        CHECK(tool.entered);
        f.run(ui_test::press_at(p), body);
        f.run(ui_test::release_at(p), body);
        CHECK(static_cast<bool>(tool)); // clicked
        f.run(ui_test::move(0, 0), body);
        CHECK(tool.exited);
        CHECK(row.bounds.w > 0);
        CHECK_FALSE(static_cast<bool>(row)); // not changed
    }

    TEST_CASE("a tool button disabled by a scope reports no mouse; active is a press begun on it (§21.4)") {
        ui_test::menu_frames f;
        nkx::button_result on{}, off{};
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_toolbar(ui) { on = nkx::ui::tool_button(ui, "Open"); }
                nkx_disabled(ui) {
                    nkx_ui_toolbar(ui) { off = nkx::ui::tool_button(ui, "Save"); }
                }
            }
        };
        f.run(ui_test::move(0, 0), body);
        REQUIRE(on.bounds.w > 0);
        REQUIRE(off.bounds.w > 0);
        const struct nk_vec2 p_on = nk_vec2(on.bounds.x + 4, on.bounds.y + 4);
        const struct nk_vec2 p_off = nk_vec2(off.bounds.x + 4, off.bounds.y + 4);
        f.run(ui_test::at(p_off), body);
        CHECK_FALSE(off.hovered);
        CHECK_FALSE(off.entered);
        // Pressed elsewhere and dragged onto it: hovered, not active
        f.run(ui_test::press_at(nk_vec2(300, 250)), body);
        f.run(ui_test::at(p_on), body);
        CHECK(on.hovered);
        CHECK_FALSE(on.active);
        f.run(ui_test::release_at(p_on), body);
        // Pressed on it and held: active
        f.run(ui_test::press_at(p_on), body);
        f.run(ui_test::at(p_on), body);
        CHECK(on.active);
        f.run(ui_test::release_at(p_on), body);
    }

    TEST_CASE("press_area: held and let go over it clicks; dragged off, it doesn't; disabled or under a modal, nothing "
              "(§22.3)") {
        ui_test::menu_frames f;
        nkx::ui::press_state state;
        nkx::button_result key{};
        bool off = false, open = false;
        const struct nk_rect r = nk_rect(50, 50, 40, 30);
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                const nkx::disabled scope(ui, off);
                key = nkx::ui::press_area(ui, state, r);
            }
            nkx_ui_modal(ui, "M", open, {.size = {80, 40}, .position = nk_vec2(300, 250)}) {}
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::move(60, 60), body);
        CHECK(key.hovered);
        CHECK(key.entered);
        CHECK(key.bounds.w == doctest::Approx(40));
        f.run(ui_test::press(60, 60), body);
        CHECK(key.active);
        CHECK(state.captured());
        f.run(ui_test::release(60, 60), body);
        CHECK(static_cast<bool>(key));
        CHECK_FALSE(key.active);
        CHECK_FALSE(state.captured());

        // Dragged off: up, not clicked
        f.run(ui_test::press(60, 60), body);
        f.run(ui_test::move(200, 200), body);
        CHECK_FALSE(key.active);
        CHECK(key.exited);
        f.run(ui_test::release(200, 200), body);
        CHECK_FALSE(static_cast<bool>(key));

        // Pressed elsewhere and dragged onto it: nothing
        f.run(ui_test::press(200, 200), body);
        f.run(ui_test::move(60, 60), body);
        CHECK_FALSE(key.active);
        f.run(ui_test::release(60, 60), body);
        CHECK_FALSE(static_cast<bool>(key));

        // Disabled: no mouse
        off = true;
        f.run(ui_test::move(61, 61), body);
        CHECK_FALSE(key.hovered);
        f.run(ui_test::press(61, 61), body);
        f.run(ui_test::release(61, 61), body);
        CHECK_FALSE(static_cast<bool>(key));
        off = false;

        // A modal while it is held lets it go
        f.run(ui_test::press(60, 60), body);
        REQUIRE(state.captured());
        open = true;
        f.run(ui_test::move(60, 60), body);
        f.run(ui_test::move(60, 60), body);
        CHECK_FALSE(state.captured());
        open = false;
        f.run(ui_test::move(60, 60), body);
        f.run(ui_test::move(60, 60), body);
        f.run(ui_test::release(60, 60), body);
        CHECK_FALSE(static_cast<bool>(key));
    }

    TEST_CASE("press_area: a modal that comes up over the held point lets the press go; released there, nothing "
              "(§22.3)") {
        ui_test::menu_frames f;
        nkx::ui::press_state state;
        nkx::button_result key{};
        bool open = false;
        int clicks = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                key = nkx::ui::press_area(ui, state, nk_rect(50, 50, 40, 30));
                clicks += key ? 1 : 0;
            }
            // Over the key: the windows under it still see the mouse there, and the button down
            nkx_ui_modal(ui, "M", open, {.size = {120, 80}, .position = nk_vec2(20, 20)}) {}
        };
        f.run(ui_test::move(60, 60), body);
        f.run(ui_test::press(60, 60), body);
        REQUIRE(state.captured());
        open = true;
        f.run(ui_test::move(61, 61), body);
        f.run(ui_test::move(61, 61), body);
        CHECK_FALSE(state.captured());
        CHECK_FALSE(key.active); // not drawn down under the modal
        f.run(ui_test::release(61, 61), body);
        CHECK(clicks == 0);
    }
}
