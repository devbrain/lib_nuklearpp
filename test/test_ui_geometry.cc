/**
 * @file test_ui_geometry.cc
 * @brief Rectangles, sizes and points: core's nkx::rect / nkx::size / nkx::point value types, from numbers of any
 * type written in place or any rect-, size- or point-like value; the toolkit takes them (docs/design/toolkit.md
 * §14.3, §22.4)
 */

#include <doctest/doctest.h>
#include <nuklearpp/layout.hh>
#include <nuklearpp/popup.hh>
#include <nuklearpp/ui/ui.hh>
#include <nuklearpp/window.hh>

#include <cstdint>
#include <optional>
#include <type_traits>

#include "ui_frames.hh"

namespace {
    struct pixel_rect {
        int x, y, w, h;
    };
    struct pixel_point {
        int x, y;
    };
    struct pixel_size {
        int width, height;
    };

    // The value types (§22.4): default constructible, from any type of their concept, to Nuklear's
    static_assert(std::is_default_constructible_v<nkx::rect>);
    static_assert(std::is_convertible_v<pixel_point, nkx::point>);
    static_assert(std::is_convertible_v<pixel_size, nkx::size>);
    static_assert(std::is_convertible_v<pixel_point, nkx::size>); // an {x, y} is a size too, as Nuklear's vec2 is
    static_assert(!std::is_convertible_v<nkx::point, nkx::size>); // but nkx::point is a position
    static_assert(!std::is_convertible_v<pixel_size, nkx::point>); // a size isn't a position
    static_assert(!std::is_convertible_v<pixel_rect, nkx::point>);
    static_assert(!std::is_convertible_v<pixel_size, nkx::rect>);
    static_assert(std::is_convertible_v<nkx::rect, struct nk_rect>);
    static_assert(std::is_convertible_v<nkx::point, struct nk_vec2>);
    static_assert(std::is_convertible_v<nkx::size, struct nk_vec2>);
    static_assert(nkx::rect(pixel_rect{1, 2, 3, 4}) == nkx::rect(1, 2, 3, 4));
    static_assert(nkx::size(pixel_size{7, 8}).h == 8.0f);

    // Numbers of any type, written in place; not bool
    static_assert(std::is_constructible_v<nkx::rect, int, int, int, int>);
    static_assert(std::is_constructible_v<nkx::rect, double, float, std::int64_t, short>);
    static_assert(!std::is_constructible_v<nkx::rect, bool, int, int, int>);
    static_assert(std::is_constructible_v<nkx::size, int, int>);
    static_assert(!std::is_constructible_v<nkx::size, int, bool>);
    static_assert(std::is_constructible_v<nkx::point, unsigned, double>);
    // Rect-like values
    static_assert(std::is_convertible_v<pixel_rect, nkx::rect>);
    static_assert(std::is_convertible_v<struct nk_rect, nkx::rect>);
    // Unscoped enum constants (a screen's size); not scoped enums, not characters
    enum screen : int { screen_w = 640, screen_h = 480 };
    enum class scoped : int { a = 1 };
    static_assert(std::is_constructible_v<nkx::size, screen, screen>);
    static_assert(!std::is_constructible_v<nkx::size, scoped, int>);
    static_assert(!std::is_constructible_v<nkx::size, char, int>);
    static_assert(!std::is_constructible_v<nkx::point, char32_t, int>);
    // Usable in constant expressions
    constexpr nkx::rect constant{1, 2, 3, 4};
    static_assert(constant.w == 3.0f);
}

TEST_SUITE("ui::geometry") {
    TEST_CASE("braced numbers of any type, and rect-like values, convert exactly") {
        const int x = 1, y = 2, w = 30, h = 40;
        const nkx::rect r{x, y, w, h};
        CHECK(r.x == doctest::Approx(1));
        CHECK(r.h == doctest::Approx(40));
        const nkx::rect p = pixel_rect{5, 6, 7, 8};
        CHECK(p.w == doctest::Approx(7));
        const nkx::size s{w, 2.5};
        CHECK(s.w == doctest::Approx(30));
        CHECK(s.h == doctest::Approx(2.5));
        const nkx::point pt{x, 4.5f};
        CHECK(pt.x == doctest::Approx(1));
        CHECK(pt.y == doctest::Approx(4.5));
        const nkx::size screen{screen_w, screen_h};
        CHECK(screen.h == doctest::Approx(480));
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
                nkx::ui::scrollbar(ui, bar, {380, 0, 16, 200});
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

    TEST_CASE("rect's helpers: edges, a half-open contains, an inset that stops at empty, moves, intersections (§22.4)") {
        constexpr nkx::rect r{10, 20, 30, 40};
        static_assert(r.right() == 40 && r.bottom() == 60);
        CHECK(r.center() == nkx::point(25, 40));
        CHECK(r.position() == nkx::point(10, 20));
        CHECK(r.extent() == nkx::size(30, 40));
        CHECK(r.contains({10, 20}));
        CHECK_FALSE(r.contains({40, 30})); // the right edge is out
        CHECK_FALSE(r.contains({20, 60})); // the bottom edge too
        CHECK(r.inset(5) == nkx::rect(15, 25, 20, 30));
        CHECK(r.inset(-2) == nkx::rect(8, 18, 34, 44));
        CHECK(r.inset(100) == nkx::rect(25, 40, 0, 0)); // past the middle: empty, at the middle
        CHECK(r.moved(1, -1) == nkx::rect(11, 19, 30, 40));
        const int dx = 3;
        const short dy = 4;
        CHECK(r.moved(dx, dy) == nkx::rect(13, 24, 30, 40)); // any numbers, as the constructors take
        CHECK(r.intersection({30, 50, 100, 100}) == nkx::rect(30, 50, 10, 10));
        const nkx::rect none = r.intersection({100, 100, 5, 5});
        CHECK(none.w == doctest::Approx(0));
        CHECK(none.h == doctest::Approx(0));
        CHECK(nkx::rect(nkx::point(1, 2), nkx::size(3, 4)) == nkx::rect(1, 2, 3, 4));
        const struct nk_rect n = r;
        CHECK(n.w == doctest::Approx(30));
    }

    TEST_CASE("option fields and results hold them: a program's own types go in, Nuklear's come out (§22.4)") {
        const nkx::ui::modal_options m{.size = pixel_size{300, 200}, .position = pixel_point{10, 20}};
        CHECK(m.size.w == doctest::Approx(300));
        REQUIRE(m.position.has_value());
        CHECK(m.position->y == doctest::Approx(20));
        nkx::ui::window_options w;
        w.min_size = pixel_size{100, 50};
        w.maximize_area = pixel_rect{0, 0, 640, 440};
        CHECK(w.min_size.h == doctest::Approx(50));
        CHECK(w.maximize_area->h == doctest::Approx(440));
        nkx::ui::window_state state;
        state.bounds = pixel_rect{5, 6, 200, 100};
        const struct nk_rect b = state.bounds; // where Nuklear's is wanted
        CHECK(b.x == doctest::Approx(5));
    }

    TEST_CASE("getters give the value types; nkx::at takes braces (§22.4)") {
        ui_test::menu_frames f;
        f.ui->set_viewport({0, 0, 640, 480});
        CHECK(f.ui->viewport().right() == doctest::Approx(640));
        float right = 0, space_bottom = 0, placed_x = 0;
        const auto body = [&](nkx::ui::context& ui) {
            nkx_window(ui, "W", nk_rect(10, 10, 300, 200), nkx::window_flags::no_scrollbar) {
                right = nkx::content_region(ui).right();
                nkx::space s(ui, 50);
                space_bottom = s.bounds().bottom();
                nkx_at(ui, {5, 6, 20, 10}) { placed_x = nkx::cell(ui).bounds.x; }
            }
        };
        f.run(ui_test::move(0, 0), body);
        CHECK(right > 10);
        CHECK(right <= 310);
        CHECK(space_bottom > 50);
        CHECK(placed_x > 10);
        CHECK(nkx::ui::outer_size(*f.ui, {100, 50}).w >= 100);
    }

    TEST_CASE("optional geometry fields take braces; otherwise they are std::optional (§25.2)") {
        const nkx::tooltip_options tip{.anchor = {}, .offset = {0, -15}};
        REQUIRE(tip.offset.has_value());
        CHECK(tip.offset->y == doctest::Approx(-15));
        const nkx::ui::modal_options m{.position = {10, 20}};
        CHECK(m.position.value_or(nkx::point{}).x == doctest::Approx(10));
        nkx::ui::window_options w{.maximize_area = {0, 0, 640, 440}, .padding = {4, 4}};
        CHECK(w.maximize_area->h == doctest::Approx(440));
        CHECK(w.padding->w == doctest::Approx(4));
        w.maximize_area = std::nullopt;
        CHECK_FALSE(w.maximize_area.has_value());
        w.drag_area = pixel_rect{1, 2, 3, 4}; // a type of the program's own
        CHECK(w.drag_area->w == doctest::Approx(3));
        const nkx::ui::title_options t{.below = {5, 6}};
        CHECK(t.below->x == doctest::Approx(5));
        const nkx::ui::menubar_options bar{.bounds = {0, 0, 300, 20}};
        CHECK(bar.bounds->w == doctest::Approx(300));
        const nkx::optional<nkx::point> none;
        CHECK_FALSE(none.has_value());
    }

    TEST_CASE("nkx::optional compares, takes a std::optional, and resets with {} (§25 review)") {
        nkx::optional<nkx::point> a{1, 2}, b{1, 2}, none;
        CHECK(a == b);
        CHECK(a != none);
        const std::optional<nkx::point> from_std = nkx::point(3, 4);
        nkx::optional<nkx::point> c = from_std;
        CHECK(c->x == doctest::Approx(3));
        const nkx::tooltip_options tip{.anchor = {}, .offset = from_std};
        CHECK(tip.offset.has_value());
        c = {};
        CHECK_FALSE(c.has_value());
        c = std::nullopt;
        CHECK_FALSE(c.has_value());
    }

    TEST_CASE("points add, subtract and scale; a rectangle around a center; values in a program's own types (§26.1)") {
        static_assert(nkx::point(1, 2) + nkx::point(10, 20) == nkx::point(11, 22));
        static_assert(nkx::point(5, 5) - nkx::point(1, 2) == nkx::point(4, 3));
        static_assert(nkx::point(1, 2) * 2.0f == nkx::point(2, 4) && 2.0f * nkx::point(1, 2) == nkx::point(2, 4));
        static_assert(nkx::rect::around({50, 40}, {20, 10}) == nkx::rect(40, 35, 20, 10));
        struct pixel_size {
            int width, height;
        };
        constexpr pixel_rect p = nkx::rect(1.9f, 2.5f, 30.7f, 40.2f).to<pixel_rect>();
        static_assert(p.x == 1 && p.y == 2 && p.w == 30 && p.h == 40); // truncated, as a cast
        constexpr pixel_point q = nkx::point(3.9f, -1.5f).to<pixel_point>();
        static_assert(q.x == 3 && q.y == -1);
        constexpr pixel_size s = nkx::size(8.5f, 9.5f).to<pixel_size>();
        static_assert(s.width == 8 && s.height == 9);
        CHECK(true);
    }
}
