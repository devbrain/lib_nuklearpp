/**
 * @file test_ui_geometry.cc
 * @brief Rectangles, sizes and points as parameters: core's any_rect / any_size / any_point, public, from numbers
 * of any type written in place or any rect- or size-like value; the toolkit takes them (docs/design/toolkit.md
 * §14.3)
 */

#include <doctest/doctest.h>
#include <nuklearpp/layout.hh>
#include <nuklearpp/ui/ui.hh>
#include <nuklearpp/window.hh>

#include <cstdint>
#include <type_traits>

#include "ui_frames.hh"

namespace {
    struct pixel_rect {
        int x, y, w, h;
    };

    // Public, and the same types as core's own signatures name
    static_assert(std::is_same_v<nkx::any_rect, nkx::detail::any_rect>);
    static_assert(std::is_same_v<nkx::any_size, nkx::detail::any_size>);
    static_assert(std::is_same_v<nkx::any_point, nkx::detail::any_point>);
    // Numbers of any type, written in place; not bool
    static_assert(std::is_constructible_v<nkx::any_rect, int, int, int, int>);
    static_assert(std::is_constructible_v<nkx::any_rect, double, float, std::int64_t, short>);
    static_assert(!std::is_constructible_v<nkx::any_rect, bool, int, int, int>);
    static_assert(std::is_constructible_v<nkx::any_size, int, int>);
    static_assert(!std::is_constructible_v<nkx::any_size, int, bool>);
    static_assert(std::is_constructible_v<nkx::any_point, unsigned, double>);
    // Rect-like values
    static_assert(std::is_convertible_v<pixel_rect, nkx::any_rect>);
    static_assert(std::is_convertible_v<struct nk_rect, nkx::any_rect>);
    // Unscoped enum constants (a screen's size); not scoped enums, not characters
    enum screen : int { screen_w = 640, screen_h = 480 };
    enum class scoped : int { a = 1 };
    static_assert(std::is_constructible_v<nkx::any_size, screen, screen>);
    static_assert(!std::is_constructible_v<nkx::any_size, scoped, int>);
    static_assert(!std::is_constructible_v<nkx::any_size, char, int>);
    static_assert(!std::is_constructible_v<nkx::any_point, char32_t, int>);
    // Usable in constant expressions
    constexpr nkx::any_rect constant{1, 2, 3, 4};
    static_assert(constant.value.w == 3.0f);
}

TEST_SUITE("ui::geometry") {
    TEST_CASE("braced numbers of any type, and rect-like values, convert exactly") {
        const int x = 1, y = 2, w = 30, h = 40;
        const nkx::any_rect r{x, y, w, h};
        CHECK(r.value.x == doctest::Approx(1));
        CHECK(r.value.h == doctest::Approx(40));
        const nkx::any_rect p = pixel_rect{5, 6, 7, 8};
        CHECK(p.value.w == doctest::Approx(7));
        const nkx::any_size s{w, 2.5};
        CHECK(s.value.x == doctest::Approx(30));
        CHECK(s.value.y == doctest::Approx(2.5));
        const nkx::any_point pt{x, 4.5f};
        CHECK(pt.value.x == doctest::Approx(1));
        CHECK(pt.value.y == doctest::Approx(4.5));
        const nkx::any_size screen{screen_w, screen_h};
        CHECK(screen.value.y == doctest::Approx(480));
    }

    TEST_CASE("the toolkit takes them: a viewport, a popup's size through its macro, a popup's anchor") {
        ui_test::menu_frames f;
        const int width = 640, height = 480;
        f.ui->set_viewport({0, 0, width, height});
        CHECK(f.ui->viewport().x == doctest::Approx(0));
        CHECK(f.ui->viewport().w == doctest::Approx(640));
        CHECK(f.ui->viewport().h == doctest::Approx(480));
        const int pw = 120, ph = 80;
        bool built = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_ui_popup(ui, "colors", {pw, ph}) {
                built = true;
            }
        };
        nkx::ui::open_popup(*f.ui, "colors", pixel_rect{20, 20, 50, 20});
        f.run(ui_test::move(0, 0), body);
        CHECK(built);
    }

    TEST_CASE("the macros pass braced rectangles of int variables, with options after them") {
        ui_test::menu_frames f;
        f.ui->set_viewport(nk_rect(0, 0, 640, 480));
        const int x = 2, y = 2, w = 40, h = 16;
        nkx::ui::scrollbar_state bar(nkx::ui::scroll_axis::vertical);
        nkx::ui::icon_view_state icons;
        bool menu_built = false;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(0, 0, 400, 300), nkx::window_flags::no_scrollbar) {
                nkx_ui_menu_at(ui, "&File", {x, y, w, h}, {.group = "bar"}) {
                    (void)nkx::ui::menu_item(ui, "&Open");
                }
                nkx_ui_context_menu(ui, "row", {x, 40, 200, h}) {
                    menu_built = true;
                    (void)nkx::ui::menu_item(ui, "&Delete");
                }
                (void)nkx::ui::scrollbar(ui, bar, {380, 0, 16, 200});
                (void)nkx::ui::icon_view(ui, "icons", icons, {}, {0, 100, 300, 100});
                (void)nkx::ui::focusable(ui, nkx::ui::focus_id(ui, "custom"), {x, 220, w, h});
            }
            nkx_ui_bar(ui, "Strip", {0, 300, 400, 20}, {.on_top = true, .activates = false, .input = true}) {}
            nkx_ui_bar(ui, "Plain", {0, 330, 400, 20}) {}
        };
        f.run(ui_test::move(0, 0), body);
        f.run(ui_test::button(NK_BUTTON_RIGHT, 50, 45, true), body);
        f.run(ui_test::button(NK_BUTTON_RIGHT, 50, 45, false), body);
        f.run(ui_test::move(0, 0), body);
        CHECK(menu_built);
        CHECK(nkx::ui::covered(*f.ui, "W", {50, 310})); // the strip is above it
        const struct nk_vec2 outer = nkx::ui::outer_size(*f.ui, {w, h});
        CHECK(outer.x >= static_cast<float>(w));
    }
}
