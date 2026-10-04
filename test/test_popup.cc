/**
 * @file test_popup.cc
 * @brief Unit tests for nk::popup, nk::context_menu, nk::tooltip, nk::tooltip_panel and widget bounds / hover
 */

#include <doctest/doctest.h>
#include <nuklearpp/button.hh>
#include <nuklearpp/combo.hh>
#include <nuklearpp/menu.hh>
#include <nuklearpp/popup.hh>
#include <nuklearpp/window.hh>

#include "widget_frames.hh"

#include <string>
#include <type_traits>

using test_support::frames;
using test_support::no_input;

namespace {
    template<typename Body>
    void click(frames& f, struct nk_rect r, Body&& body, nk_buttons button = NK_BUTTON_LEFT) {
        const int x = static_cast<int>(r.x + r.w / 2);
        const int y = static_cast<int>(r.y + r.h / 2);
        f.run([=](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_button(c, button, x, y, nk_true);
        }, body);
        f.run([=](nk_context* c) { nk_input_button(c, button, x, y, nk_false); }, body);
    }

    auto hover_at(int x, int y) {
        return [=](nk_context* c) { nk_input_motion(c, x, y); };
    }

    float text_x(const frames& f, const std::string& text) {
        for (const auto& t : f.texts) {
            if (t.text == text) {
                return t.x;
            }
        }
        FAIL("text not drawn: " << text);
        return 0.0f;
    }
}

TEST_SUITE("nuklearpp_popup") {

    // =========================================================================
    // Bounds and hover in results
    // =========================================================================

    TEST_CASE("widgets report their cell; labels report bounds and hover") {
        frames f;
        struct nk_rect expected{};
        nk::button_result button;
        nk::display_result label;
        auto body = [&](nk::context_ref ctx) {
            nk_row(ctx, 30, 2) {
                expected = nk::next_widget_bounds(ctx);
                button = nk::button(ctx, "OK");
                label = nk::label(ctx, "Port");
            }
        };
        f.run(no_input, body);
        CHECK(button.bounds.x == expected.x);
        CHECK(button.bounds.w == expected.w);
        CHECK(label.bounds.x > button.bounds.x);
        CHECK_FALSE(label.hovered);

        f.run(hover_at(static_cast<int>(label.bounds.x + 5), static_cast<int>(label.bounds.y + 5)), body);
        CHECK(label.hovered);
        CHECK_FALSE(button.hovered);
    }

    // =========================================================================
    // nk::popup
    // =========================================================================

    TEST_CASE("a popup shows while its bool is true, and setting it false closes it") {
        frames f;
        bool open = false;
        bool close_now = false;
        int runs = 0;
        auto body = [&](nk::context_ref ctx) {
            nk_popup(ctx, open, "Error", {20, 100, 220, 90}) {
                ++runs;
                nk_row(ctx, 25, 1) { nk::label(ctx, "A terrible error"); }
                if (close_now) {
                    open = false;
                }
            }
        };
        f.run(no_input, body);
        CHECK(runs == 0);

        open = true;
        f.run(no_input, body);
        CHECK(runs == 1);
        CHECK(f.drew("A terrible error"));

        close_now = true;
        f.run(no_input, body); // closes from inside
        close_now = false;
        f.run(no_input, body);
        CHECK(runs == 2);
        CHECK_FALSE(open);

        open = true; // shown again on request
        f.run(no_input, body);
        CHECK(runs == 3);
    }

    TEST_CASE("closing from inside by other means also resets the bool") {
        frames f;
        bool open = true;
        bool close_now = true;
        int runs = 0;
        auto body = [&](nk::context_ref ctx) {
            nk_popup(ctx, open, "Info", {10, 10, 100, 60}) {
                ++runs;
                if (close_now) {
                    nk::menu_close(ctx); // closes the enclosing popup
                    close_now = false;
                }
            }
        };
        f.run(no_input, body);
        CHECK_FALSE(open);
        f.run(no_input, body);
        CHECK(runs == 1); // Nuklear alone would show it again here
    }

    TEST_CASE("the close button closes a popup and resets its bool") {
        frames f;
        bool open = true;
        struct nk_rect bounds{};
        struct nk_vec2 close_button{};
        auto body = [&](nk::context_ref ctx) {
            nk_popup(ctx, {.flags = nk::popup_flags::title | nk::popup_flags::closable}, open, "About",
                     {20, 100, 200, 100}) {
                bounds = ctx.native()->current->bounds;
                const auto& header = nk::style(ctx).window.header;
                const float h = ctx.native()->style.font->height + 2 * header.padding.y;
                close_button = nk_vec2(bounds.x + bounds.w - header.padding.x - h / 2, bounds.y + h / 2);
            }
        };
        f.run(no_input, body);
        REQUIRE(open);
        click(f, nk_rect(close_button.x - 1, close_button.y - 1, 2, 2), body);
        f.run(no_input, body);
        CHECK_FALSE(open);
    }

    TEST_CASE("a popup blocks its window") {
        frames f;
        bool open = false;
        struct nk_rect button_bounds{};
        bool fired = false;
        auto body = [&](nk::context_ref ctx) {
            nk_row(ctx, 30, 1) {
                const auto r = nk::button(ctx, "Behind");
                button_bounds = r.bounds;
                fired = fired || r.clicked;
            }
            nk_popup(ctx, open, "Modal", {200, 300, 150, 80}) {
                nk_row(ctx, 25, 1) { nk::label(ctx, "modal"); }
            }
        };
        f.run(no_input, body);
        click(f, button_bounds, body);
        CHECK(fired);

        fired = false;
        open = true;
        f.run(no_input, body);
        click(f, button_bounds, body);
        CHECK_FALSE(fired);
    }

    TEST_CASE("one popup per window: a second one isn't shown and its bool is reset") {
        frames f;
        bool first = true;
        bool second = true;
        f.run(no_input, [&](nk::context_ref ctx) {
            nk_popup(ctx, first, "First", {10, 10, 100, 60}) {}
            nk_popup(ctx, second, "Second", {10, 80, 100, 60}) {}
        });
        CHECK(first);
        CHECK_FALSE(second);
    }

    TEST_CASE("popup options") {
        frames f;
        bool open = true;
        nk_flags flags = 0;
        f.run(no_input, [&](nk::context_ref ctx) {
            nk_popup(ctx, {.flags = nk::popup_flags::title | nk::popup_flags::closable, .fit_height = true}, open,
                     "About", {20, 100, 300, 190}) {
                flags = ctx.native()->current->flags;
            }
        });
        CHECK(f.drew("About"));                     // the title is shown
        CHECK((flags & NK_WINDOW_CLOSABLE) != 0);
        CHECK((flags & NK_WINDOW_DYNAMIC) != 0);    // fit_height
    }

    // =========================================================================
    // nk::context_menu
    // =========================================================================

    TEST_CASE("a right-click opens a context menu; an item fires and closes it") {
        frames f;
        struct nk_rect trigger{};
        struct nk_rect item{};
        bool open = false;
        bool fired = false; // on whichever frame of a click the item fires (press or release, per the build)
        auto body = [&](nk::context_ref ctx) {
            open = false;
            nk_row(ctx, 30, 1, 160.0f) {
                trigger = nk::label(ctx, "Right click me").bounds;
            }
            nk_context_menu(ctx, trigger, {120, 200}) {
                open = true;
                nk_row(ctx, 25, 1) {
                    item = nk::next_widget_bounds(ctx);
                    fired = fired || nk::menu_item(ctx, "About").clicked;
                }
            }
        };
        f.run(no_input, body);
        click(f, trigger, body); // a left click doesn't open it
        f.run(no_input, body);
        CHECK_FALSE(open);

        click(f, trigger, body, NK_BUTTON_RIGHT);
        f.run(no_input, body);
        CHECK(open);
        CHECK(f.drew("About"));

        fired = false;
        click(f, item, body);
        CHECK(fired);
        f.run(no_input, body);
        CHECK_FALSE(open);
    }

    // =========================================================================
    // Tooltips
    // =========================================================================

    TEST_CASE("tooltips show text near the mouse, anchored as asked") {
        frames f;
        f.run(hover_at(100, 200), [](nk::context_ref ctx) {
            nk_row(ctx, 30, 1) { nk::label(ctx, "target"); }
            nk::tooltip(ctx, "Saves ", 3, " files");
        });
        REQUIRE(f.drew("Saves 3 files"));
        const float default_x = text_x(f, "Saves 3 files");

        f.run(hover_at(100, 200), [](nk::context_ref ctx) {
            nk::tooltip(ctx, {.anchor = nk::tooltip_anchor::top_right}, "Saves 3 files");
        });
        REQUIRE(f.drew("Saves 3 files"));
        CHECK(text_x(f, "Saves 3 files") < default_x); // to the left of the mouse

        // an offset replaces the style's default offset
        f.run(hover_at(100, 200), [](nk::context_ref ctx) {
            nk::tooltip(ctx, {.offset = nk_vec2(0, 0)}, "Saves 3 files");
        });
        const float no_offset = text_x(f, "Saves 3 files");
        f.run(hover_at(100, 200), [](nk::context_ref ctx) {
            nk::tooltip(ctx, {.offset = nk_vec2(40, 0)}, "Saves 3 files");
        });
        CHECK(text_x(f, "Saves 3 files") == doctest::Approx(no_offset + 40.0f).epsilon(0.01));
    }

    TEST_CASE("a tooltip panel holds any content") {
        frames f;
        bool content = false;
        f.run(hover_at(100, 200), [&](nk::context_ref ctx) {
            nk_tooltip_panel(ctx, 200) {
                content = true;
                nk_row(ctx, 20, 1) { nk::label(ctx, "inside the tooltip"); }
            }
        });
        CHECK(content);
        CHECK(f.drew("inside the tooltip"));
    }

    TEST_CASE("geometry arguments take any rect or size type, or braces; popup flags may come last") {
        struct my_rect { int x, y, width, height; };
        struct my_size { int width, height; };
        static_assert(std::is_constructible_v<nk::popup, nk::context_ref, bool&, const char*, my_rect>);
        static_assert(std::is_constructible_v<nk::popup, nk::context_ref, bool&, const char*, my_rect,
                                              nk::popup_flags>);
        static_assert(std::is_constructible_v<nk::context_menu, nk::context_ref, my_rect, my_size>);
        static_assert(std::is_constructible_v<nk::menu, nk::context_ref, const char*, my_size>);
        static_assert(std::is_constructible_v<nk::dropdown, nk::context_ref, my_size, const char*>);
        static_assert(!std::is_constructible_v<nk::menu, nk::context_ref, const char*, my_rect>); // a rect isn't a size

        frames f;
        bool open = true;
        f.run(no_input, [&](nk::context_ref ctx) {
            nk_popup(ctx, open, "Titled", my_rect{20, 100, 200, 100}, nk::popup_flags::title) {
                nk_row(ctx, 20, 1) { nk::label(ctx, "inside"); }
            }
        });
        CHECK(f.drew("Titled")); // the title flag, given last
        CHECK(f.drew("inside"));

        f.run(no_input, [&](nk::context_ref ctx) {
            nk_row(ctx, 25, 2) {
                nk_menu(ctx, "Menu", my_size{120, 200}) {}
                nk_dropdown(ctx, {120, 200}, "Pick") {}
            }
            nk_context_menu(ctx, {0, 0, 100, 100}, my_size{150, 100}) {}
        });
        CHECK(f.drew("Menu"));
        CHECK(f.drew("Pick"));
        CHECK(nk::set_window_size(nk::context_ref(&f.ctx), "Widgets", {300, 500}));    // braces for a size
        CHECK(nk::set_window_position(nk::context_ref(&f.ctx), "Widgets", {0, 0})); // and for a point

        // What each parameter kind accepts
        static_assert(std::is_convertible_v<my_rect, nk::detail::any_rect>);
        static_assert(!std::is_convertible_v<my_size, nk::detail::any_rect>);
        static_assert(std::is_convertible_v<my_size, nk::detail::any_size>);
        static_assert(std::is_convertible_v<struct nk_vec2, nk::detail::any_size>);
        static_assert(!std::is_convertible_v<my_rect, nk::detail::any_size>);
        static_assert(std::is_convertible_v<struct nk_vec2, nk::detail::any_point>);
        static_assert(!std::is_convertible_v<my_rect, nk::detail::any_point>);
        static_assert(!std::is_convertible_v<my_size, nk::detail::any_point>); // a size isn't a position
    }
}
