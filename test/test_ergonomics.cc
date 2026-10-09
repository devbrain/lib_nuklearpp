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
    concept label_callable = requires(nkx::context_ref ctx, const Args&... args) { nkx::label(ctx, args...); };

    template<typename... Args>
    concept button_callable = requires(nkx::context_ref ctx, const Args&... args) { nkx::button(ctx, args...); };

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
        static_assert(label_callable<nkx::align, const char*>);
        static_assert(label_callable<nkx::flags<nkx::align>, const char*>);
        static_assert(label_callable<struct nk_color, const char*>);
        static_assert(button_callable<nkx::trigger, const char*>);
        static_assert(button_callable<nkx::align, const char*>);

        frames f;
        f.run(no_input, [](nkx::context_ref ctx) {
            nkx_row(ctx, 20, 1) { nkx::label(ctx, nkx::align::right, "Right"); }
            nkx_row(ctx, 20, 1) { nkx::label(ctx, "Left"); }
            nkx_row(ctx, 20, 1) { nkx::label(ctx, nk_rgb(255, 0, 0), "Red"); }
            nkx_row(ctx, 20, 1) { nkx::label_wrap(ctx, nk_rgb(0, 255, 0), "Green"); }
            nkx_row(ctx, 20, 1) { (void)nkx::menu_item(ctx, nkx::align::right, "Item"); }
        });
        CHECK(text_x(f, "Right") > text_x(f, "Left") + 100); // aligned right, not "4Right"
        CHECK(f.drew("Red"));
        CHECK(f.drew("Green"));
        CHECK(f.drew("Item"));

        bool fired = false;
        auto w = make_widget([&fired](nkx::context_ref ctx) {
            const auto b = nkx::button(ctx, nkx::trigger::press, "Fire");
            fired = fired || static_cast<bool>(b);
            return b;
        });
        (void)w.press();
        CHECK(fired); // fired on the press, whatever the build's trigger
    }

    TEST_CASE("a list view can't be tested as a temporary") {
        static_assert(!std::is_constructible_v<bool, nkx::list_view>);
        static_assert(!std::is_constructible_v<bool, nkx::list_view&&>);
        static_assert(std::is_constructible_v<bool, const nkx::list_view&>);
        CHECK(true);
    }

    TEST_CASE("rows and grids take a column list computed at run time") {
        frames f;
        std::vector<nkx::column_width> columns{nkx::px(80), nkx::fill};
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 20, std::span<const nkx::column_width>(columns)) {
                nkx::label(ctx, "a");
                nkx::label(ctx, "b");
            }
            nkx_grid(ctx, 20, columns) {
                nkx::label(ctx, "c");
                nkx::label(ctx, "d");
                nkx::label(ctx, "e"); // the grid repeats the columns
            }
        });
        CHECK(text_x(f, "b") - text_x(f, "a") == doctest::Approx(80 + nkx::style(nkx::context_ref(&f.ctx)).window.spacing.x).epsilon(0.05));
        CHECK(f.drew("e"));
    }

    TEST_CASE("combo items written in place") {
        int level = 1;
        auto w = make_widget([&level](nkx::context_ref ctx) { return nkx::combo(ctx, level, {"Low", "Medium", "High"}); });
        (void)w.idle();
        CHECK(w.f.drew("Medium"));
        std::size_t pick = 2;
        auto opts = make_widget([&pick](nkx::context_ref ctx) {
            return nkx::combo(ctx, {.item_height = 20}, pick, {"A", "B", "C"});
        });
        (void)opts.idle();
        CHECK(opts.f.drew("C"));
    }

    TEST_CASE("declared trees: no macro, one state per place they are written") {
        frames f;
        bool first_open = false;
        bool second_open = false;
        const auto body = [&](nkx::context_ref ctx) {
            if (auto t = nkx::tree(ctx, {.open = true}, nkx::tree_kind::tab, "First")) { first_open = true; }
            if (auto t = nkx::tree(ctx, nkx::tree_kind::tab, "Second")) { second_open = true; }
            bool selected = false;
            if (auto e = nkx::tree_element(ctx, nkx::tree_kind::node, selected, "Element")) {}
        };
        f.run(no_input, body);
        CHECK(first_open);    // its own state: open
        CHECK_FALSE(second_open); // a different place: still closed
        CHECK(f.drew("Element"));

        // Two declared trees on one line are told apart by their column
        bool a = false, b = false;
        f.run(no_input, [&](nkx::context_ref ctx) {
            if (auto x = nkx::tree(ctx, {.open = true}, nkx::tree_kind::node, "A")) { a = true; } if (auto y = nkx::tree(ctx, nkx::tree_kind::node, "B")) { b = true; }
        });
        CHECK(a);
        CHECK_FALSE(b);
    }

    TEST_CASE("context_ref: from a context object, and -> to its fields") {
        frames f;
        const nkx::context_ref ref(f.ctx);
        CHECK(ref.native() == &f.ctx);
        CHECK(&ref->style == &f.ctx.style);
    }

    TEST_CASE("labels report entered and left") {
        auto w = make_widget([](nkx::context_ref ctx) { return nkx::label(ctx, "Hover me"); });
        const int x = w.x_at(0.5f);
        const int y = w.y_mid();
        const auto in = w.frame([=](nk_context* c) { nk_input_motion(c, x, y); });
        CHECK(in.hovered);
        CHECK(in.entered);
        const auto stay = w.idle();
        CHECK_FALSE(stay.entered);
        const auto out = w.frame([=](nk_context* c) { nk_input_motion(c, x, y + 300); });
        CHECK(out.exited);
        CHECK_FALSE(out.hovered);
    }

    TEST_CASE("the same scope macro nests on one source line") {
        frames f;
        f.run(no_input, [](nkx::context_ref ctx) {
            nkx_row(ctx, 60, 1) { nkx_group(ctx, "outer") { nkx_row(ctx, 20, 1) { nkx_group(ctx, "inner") { nkx_row(ctx, 20, 1) { nkx::label(ctx, "deep"); } } } } }
        });
        CHECK(f.drew("deep"));
    }

    TEST_CASE("an unfocused string field doesn't reserve typing room; a click still types") {
        std::string text = "abc";
        text.shrink_to_fit();
        const std::size_t capacity = text.capacity();
        auto w = make_widget([&text](nkx::context_ref ctx) { return nkx::edit(ctx, text); });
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

    TEST_CASE("nkx_window: the block form of a window; current_window answers inside it") {
        nk_user_font font = test_support::make_font();
        nk_context ctx{};
        nk_init_default(&ctx, &font);
        const nkx::context_ref ref(ctx);
        struct nk_rect from_block{}, from_scope{};
        bool ran = false;
        const auto helper = [](nkx::context_ref c) { return nkx::current_window(c).content_region(); };

        nk_input_begin(&ctx);
        nk_input_end(&ctx);
        nkx_window(ref, "Block", nk_rect(10, 20, 300, 200), nkx::window_flags::title) {
            ran = true;
            from_block = helper(ref); // a helper that only gets the context
            CHECK(nkx::current_window(ref).bounds().x == doctest::Approx(10));
        }
        if (auto win = nkx::window(ref, "Scope", nk_rect(10, 20, 300, 200), nkx::window_flags::title)) {
            from_scope = win.content_region();
            CHECK(win.view().bounds().w == doctest::Approx(300));
        }
        nk_clear(&ctx);
        CHECK(ran);
        CHECK(from_block.y == doctest::Approx(from_scope.y)); // same geometry, either form
        CHECK(from_block.h == doctest::Approx(from_scope.h));

        // A collapsed window skips the block (and still ends)
        bool collapsed_ran = false;
        REQUIRE(nkx::set_window_collapsed(ref, "Block", true));
        nk_input_begin(&ctx);
        nk_input_end(&ctx);
        nkx_window(ref, "Block", nk_rect(10, 20, 300, 200), nkx::window_flags::title) { collapsed_ran = true; }
        CHECK(ctx.current == nullptr);
        nk_clear(&ctx);
        CHECK_FALSE(collapsed_ran);
        nk_free(&ctx);
    }

    TEST_CASE("current_space gives the same geometry as the space scope") {
        frames f;
        f.run(no_input, [](nkx::context_ref ctx) {
            nkx::space space(ctx, 120);
            const nkx::space_view view = nkx::current_space(ctx);
            CHECK(view.bounds().x == doctest::Approx(space.bounds().x));
            CHECK(view.bounds().y == doctest::Approx(space.bounds().y));
            CHECK(view.bounds().w == doctest::Approx(space.bounds().w));
            CHECK(view.bounds().h == doctest::Approx(120));
            CHECK(view.to_local(space.to_screen(nk_vec2(5, 7))).y == doctest::Approx(7));
        });
    }
}

