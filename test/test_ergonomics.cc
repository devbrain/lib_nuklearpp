/**
 * @file test_ergonomics.cc
 * @brief Unit tests for the API polish: option shortcuts, run-time column lists, in-place combo items, declared
 * trees, context_ref conveniences, label hover events, macros on one line, and lean unfocused text fields
 */

#include <doctest/doctest.h>
#include <nuklearpp/nuklearpp.hh>

#include "widget_frames.hh"

#include <array>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

using test_support::frames;
using test_support::make_widget;
using test_support::no_input;

namespace {
    template<typename... Args>
    concept label_callable = requires(nk::context_ref ctx, const Args&... args) { nk::label(ctx, args...); };

    template<typename... Args>
    concept button_callable = requires(nk::context_ref ctx, const Args&... args) { nk::button(ctx, args...); };

    [[nodiscard]] float text_x(const frames& f, const std::string& text) {
        for (const auto& t : f.texts) {
            if (t.text == text) {
                return t.x;
            }
        }
        return -1;
    }
}

TEST_SUITE("nuklearpp_ergonomics") {

    TEST_CASE("an alignment, color or trigger alone stands for the options") {
        static_assert(label_callable<nk::align, const char*>);
        static_assert(label_callable<nk::flags<nk::align>, const char*>);
        static_assert(label_callable<struct nk_color, const char*>);
        static_assert(button_callable<nk::trigger, const char*>);
        static_assert(button_callable<nk::align, const char*>);

        frames f;
        f.run(no_input, [](nk::context_ref ctx) {
            nk_row(ctx, 20, 1) { nk::label(ctx, nk::align::right, "Right"); }
            nk_row(ctx, 20, 1) { nk::label(ctx, "Left"); }
            nk_row(ctx, 20, 1) { nk::label(ctx, nk_rgb(255, 0, 0), "Red"); }
            nk_row(ctx, 20, 1) { nk::label_wrap(ctx, nk_rgb(0, 255, 0), "Green"); }
            nk_row(ctx, 20, 1) { (void)nk::menu_item(ctx, nk::align::right, "Item"); }
        });
        CHECK(text_x(f, "Right") > text_x(f, "Left") + 100); // aligned right, not "4Right"
        CHECK(f.drew("Red"));
        CHECK(f.drew("Green"));
        CHECK(f.drew("Item"));

        bool fired = false;
        auto w = make_widget([&fired](nk::context_ref ctx) {
            const auto b = nk::button(ctx, nk::trigger::press, "Fire");
            fired = fired || static_cast<bool>(b);
            return b;
        });
        (void)w.press();
        CHECK(fired); // fired on the press, whatever the build's trigger
    }

    TEST_CASE("a list view can't be tested as a temporary") {
        static_assert(!std::is_constructible_v<bool, nk::list_view>);
        static_assert(!std::is_constructible_v<bool, nk::list_view&&>);
        static_assert(std::is_constructible_v<bool, const nk::list_view&>);
        CHECK(true);
    }

    TEST_CASE("rows and grids take a column list computed at run time") {
        frames f;
        std::vector<nk::column_width> columns{nk::px(80), nk::fill};
        f.run(no_input, [&](nk::context_ref ctx) {
            nk_row(ctx, 20, std::span<const nk::column_width>(columns)) {
                nk::label(ctx, "a");
                nk::label(ctx, "b");
            }
            nk_grid(ctx, 20, columns) {
                nk::label(ctx, "c");
                nk::label(ctx, "d");
                nk::label(ctx, "e"); // the grid repeats the columns
            }
        });
        CHECK(text_x(f, "b") - text_x(f, "a") == doctest::Approx(80 + nk::style(nk::context_ref(&f.ctx)).window.spacing.x).epsilon(0.05));
        CHECK(f.drew("e"));
    }

    TEST_CASE("combo items written in place") {
        int level = 1;
        auto w = make_widget([&level](nk::context_ref ctx) { return nk::combo(ctx, level, {"Low", "Medium", "High"}); });
        (void)w.idle();
        CHECK(w.f.drew("Medium"));
        std::size_t pick = 2;
        auto opts = make_widget([&pick](nk::context_ref ctx) {
            return nk::combo(ctx, {.item_height = 20}, pick, {"A", "B", "C"});
        });
        (void)opts.idle();
        CHECK(opts.f.drew("C"));
    }

    TEST_CASE("declared trees: no macro, one state per place they are written") {
        frames f;
        bool first_open = false;
        bool second_open = false;
        const auto body = [&](nk::context_ref ctx) {
            if (auto t = nk::tree(ctx, nk::tree_kind::tab, {.open = true}, "First")) { first_open = true; }
            if (auto t = nk::tree(ctx, nk::tree_kind::tab, "Second")) { second_open = true; }
            bool selected = false;
            if (auto e = nk::tree_element(ctx, nk::tree_kind::node, selected, "Element")) {}
        };
        f.run(no_input, body);
        CHECK(first_open);    // its own state: open
        CHECK_FALSE(second_open); // a different place: still closed
        CHECK(f.drew("Element"));

        // Two declared trees on one line are told apart by their column
        bool a = false, b = false;
        f.run(no_input, [&](nk::context_ref ctx) {
            if (auto x = nk::tree(ctx, nk::tree_kind::node, {.open = true}, "A")) { a = true; } if (auto y = nk::tree(ctx, nk::tree_kind::node, "B")) { b = true; }
        });
        CHECK(a);
        CHECK_FALSE(b);
    }

    TEST_CASE("context_ref: from a context object, and -> to its fields") {
        frames f;
        const nk::context_ref ref(f.ctx);
        CHECK(ref.native() == &f.ctx);
        CHECK(&ref->style == &f.ctx.style);
    }

    TEST_CASE("labels report entered and left") {
        auto w = make_widget([](nk::context_ref ctx) { return nk::label(ctx, "Hover me"); });
        const int x = w.x_at(0.5f);
        const int y = w.y_mid();
        const auto in = w.frame([=](nk_context* c) { nk_input_motion(c, x, y); });
        CHECK(in.hovered);
        CHECK(in.entered);
        const auto stay = w.idle();
        CHECK_FALSE(stay.entered);
        const auto out = w.frame([=](nk_context* c) { nk_input_motion(c, x, y + 300); });
        CHECK(out.left);
        CHECK_FALSE(out.hovered);
    }

    TEST_CASE("the same scope macro nests on one source line") {
        frames f;
        f.run(no_input, [](nk::context_ref ctx) {
            nk_row(ctx, 60, 1) { nk_group(ctx, "outer") { nk_row(ctx, 20, 1) { nk_group(ctx, "inner") { nk_row(ctx, 20, 1) { nk::label(ctx, "deep"); } } } } }
        });
        CHECK(f.drew("deep"));
    }

    TEST_CASE("an unfocused string field doesn't reserve typing room; a click still types") {
        std::string text = "abc";
        text.shrink_to_fit();
        const std::size_t capacity = text.capacity();
        auto w = make_widget([&text](nk::context_ref ctx) { return nk::edit(ctx, text); });
        (void)w.idle();
        (void)w.idle();
        CHECK(text == "abc");
        CHECK(text.capacity() <= capacity + 16); // grew by the terminator at most, not by a kilobyte

        // Typing in the frame the field is clicked goes in
        const int x = w.x_at(0.5f);
        const int y = w.y_mid();
        (void)w.frame([=](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
            nk_input_char(c, 'd');
        });
        (void)w.frame([=](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); nk_input_char(c, 'e'); });
        CHECK(text.find('d') != std::string::npos); // typed in the frame of the press: there was room for it
        CHECK(text.find('e') != std::string::npos);
    }
}
