/**
 * @file test_toggle.cc
 * @brief Unit tests for nkx::checkbox, nkx::radio and nkx::selectable
 */

#include <doctest/doctest.h>
#include <nuklearpp/toggle.hh>
#include <nuklearpp/window.hh>

#include "widget_frames.hh"

#include <string>
#include <type_traits>

using test_support::frames;
using test_support::make_widget;
using test_support::no_input;

namespace {
    enum class difficulty { easy, normal, hard };

    template<typename... Args>
    concept checkbox_callable = requires(nkx::context_ref ctx, Args&... args) { nkx::checkbox(ctx, args...); };

    template<typename... Args>
    concept selectable_callable = requires(nkx::context_ref ctx, Args&... args) { nkx::selectable(ctx, args...); };
}

TEST_SUITE("nuklearpp_toggle") {

    TEST_CASE("results are widget_result, testing as changed") {
        static_assert(std::is_constructible_v<bool, nkx::widget_result>);
        static_assert(!std::is_convertible_v<nkx::widget_result, bool>);
        static_assert(checkbox_callable<bool, const char*>);
        static_assert(!checkbox_callable<int, const char*>);    // the value must be a bool
        static_assert(selectable_callable<bool, const char*>);  // on/off
        static_assert(selectable_callable<int, int, const char*>); // single selection
        static_assert(selectable_callable<bool, nkx::symbol, const char*>); // symbol on the left
        static_assert(selectable_callable<bool, const char*, nkx::symbol>); // symbol on the right
        static_assert(selectable_callable<bool, nkx::symbol>);              // symbol only
        static_assert(selectable_callable<int, int, nkx::symbol, const char*, int>);
        CHECK(true);
    }

    // =========================================================================
    // nkx::checkbox
    // =========================================================================

    TEST_CASE("checkbox flips its bool on click") {
        bool value = false;
        auto w = make_widget([&value](nkx::context_ref ctx) { return nkx::checkbox(ctx, value, "Check"); });
        const auto first = w.click();
        CHECK(first.changed);
        CHECK(value);
        const auto idle = w.idle();
        CHECK_FALSE(idle.changed);
        CHECK(value);
        (void)w.click();
        CHECK_FALSE(value);
    }

    TEST_CASE("a disabled checkbox doesn't change") {
        bool value = false;
        auto w = make_widget([&value](nkx::context_ref ctx) {
            nkx::widget_result r;
            nkx_disabled(ctx) { r = nkx::checkbox(ctx, value, "Check"); }
            return r;
        });
        CHECK_FALSE(w.click().changed);
        CHECK_FALSE(value);
    }

    TEST_CASE("checkbox text is joined, and box_right puts the text first") {
        bool value = false;
        frames f;
        float box_left_text = 0.0f;
        float box_right_text = 0.0f;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) { nkx::checkbox(ctx, value, "Item ", 3); }
        });
        REQUIRE(f.drew("Item 3"));
        box_left_text = f.texts[0].x;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) { nkx::checkbox(ctx, {.box_right = true}, value, "Item ", 3); }
        });
        REQUIRE(f.drew("Item 3"));
        box_right_text = f.texts[0].x;
        CHECK(box_right_text < box_left_text);
    }

    TEST_CASE("a flags checkbox flips one bit and leaves the others") {
        nkx::flags<nkx::window_flags> wflags = nkx::window_flags::title | nkx::window_flags::movable;
        auto w = make_widget([&wflags](nkx::context_ref ctx) {
            return nkx::checkbox(ctx, wflags, nkx::window_flags::border, "Border");
        });
        CHECK(w.click().changed);
        CHECK(wflags == (nkx::window_flags::title | nkx::window_flags::movable | nkx::window_flags::border));
        (void)w.click();
        CHECK(wflags == (nkx::window_flags::title | nkx::window_flags::movable));
    }

    // =========================================================================
    // nkx::radio
    // =========================================================================

    TEST_CASE("radio selects its value, and clicking it again keeps it selected") {
        difficulty selected = difficulty::easy;
        auto w = make_widget([&selected](nkx::context_ref ctx) {
            return nkx::radio(ctx, selected, difficulty::hard, "Hard");
        });
        CHECK_FALSE(w.idle().changed);
        CHECK(selected == difficulty::easy);

        CHECK(w.click().changed);
        CHECK(selected == difficulty::hard);

        CHECK_FALSE(w.click().changed); // Nuklear's option would have turned off here
        CHECK(selected == difficulty::hard);
    }

    TEST_CASE("radio draws as selected only for its own value") {
        difficulty selected = difficulty::normal;
        frames f;
        nkx::widget_result easy;
        nkx::widget_result normal;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 2) {
                easy = nkx::radio(ctx, selected, difficulty::easy, "Easy");
                normal = nkx::radio(ctx, {.box_right = true}, selected, difficulty::normal, "Normal");
            }
        });
        CHECK(f.drew("Easy"));
        CHECK(f.drew("Normal"));
        CHECK_FALSE(easy.changed);
        CHECK_FALSE(normal.changed);
        CHECK(selected == difficulty::normal);
    }

    TEST_CASE("radio over a bool and over an index") {
        bool on = false;
        auto w = make_widget([&on](nkx::context_ref ctx) { return nkx::radio(ctx, on, true, "On"); });
        (void)w.click();
        CHECK(on);

        std::size_t index = 0;
        auto w2 = make_widget([&index](nkx::context_ref ctx) { return nkx::radio(ctx, index, 2, "Third"); });
        (void)w2.click();
        CHECK(index == 2);
    }

    // =========================================================================
    // nkx::selectable
    // =========================================================================

    TEST_CASE("a bool selectable flips on click") {
        bool grid = false;
        auto w = make_widget([&grid](nkx::context_ref ctx) { return nkx::selectable(ctx, grid, "Grid"); });
        CHECK(w.click().changed);
        CHECK(grid);
        (void)w.click();
        CHECK_FALSE(grid);
    }

    TEST_CASE("a single-selection selectable selects its value and keeps it") {
        int selected = 0;
        auto w = make_widget([&selected](nkx::context_ref ctx) {
            return nkx::selectable(ctx, {.align = nkx::align::right}, selected, 3, "Row ", 3);
        });
        CHECK(w.click().changed);
        CHECK(selected == 3);
        CHECK_FALSE(w.click().changed);
        CHECK(selected == 3);
        CHECK(w.f.drew("Row 3"));
    }

    TEST_CASE("a symbol first sits on the left, with the text right-aligned by default") {
        bool selected = false;
        auto w = make_widget([&selected](nkx::context_ref ctx) {
            return nkx::selectable(ctx, selected, nkx::symbol::circle_solid, selected ? "Selected" : "Unselected");
        });
        (void)w.idle();
        REQUIRE(w.f.filled_circles.size() == 1);
        const struct nk_rect symbol = w.f.filled_circles.front();
        CHECK(symbol.x + symbol.w < w.cell.x + w.cell.w / 2);
        REQUIRE(w.f.texts.size() == 1);
        CHECK(w.f.texts.front().text == "Unselected");
        CHECK(w.f.texts.front().x > w.cell.x + w.cell.w / 2); // right-aligned: clear of the symbol
        CHECK(w.click().changed);
        CHECK(selected);
        (void)w.idle();
        CHECK(w.f.drew("Selected"));
    }

    TEST_CASE("a symbol last sits on the right, with the text left-aligned") {
        bool open = false;
        auto w = make_widget([&open](nkx::context_ref ctx) {
            return nkx::selectable(ctx, open, "Details ", 2, nkx::symbol::circle_solid);
        });
        (void)w.idle();
        REQUIRE(w.f.filled_circles.size() == 1);
        CHECK(w.f.filled_circles.front().x > w.cell.x + w.cell.w / 2);
        REQUIRE(w.f.texts.size() == 1);
        CHECK(w.f.texts.front().text == "Details 2"); // the text arguments around the symbol are joined
        CHECK(w.f.texts.front().x < w.cell.x + w.cell.w / 2);
    }

    TEST_CASE("a symbol first allows centered text; symbol-only rows draw no text") {
        bool a = false;
        auto centered = make_widget([&a](nkx::context_ref ctx) {
            return nkx::selectable(ctx, {.align = nkx::align::center}, a, nkx::symbol::circle_solid, "Mid");
        });
        (void)centered.idle();
        REQUIRE(centered.f.texts.size() == 1);
        const float middle = centered.cell.x + centered.cell.w / 2;
        CHECK(centered.f.texts.front().x > centered.cell.x + 40);
        CHECK(centered.f.texts.front().x < middle);

        bool b = false;
        auto only = make_widget([&b](nkx::context_ref ctx) { return nkx::selectable(ctx, b, nkx::symbol::circle_solid); });
        (void)only.idle();
        CHECK(only.f.filled_circles.size() == 1);
        CHECK_FALSE(only.f.drew("Unselected")); // no text of its own (Nuklear needs some: a space is passed)
        CHECK(only.click().changed);
        CHECK(b);
    }

    TEST_CASE("an empty label doesn't trip Nuklear's assert") {
        bool on = false;
        const std::string empty;
        auto w = make_widget([&](nkx::context_ref ctx) { return nkx::selectable(ctx, on, empty); });
        CHECK(w.click().changed);
        CHECK(on);
    }

    TEST_CASE("a single-selection selectable takes a symbol too") {
        difficulty level = difficulty::easy;
        auto w = make_widget([&level](nkx::context_ref ctx) {
            return nkx::selectable(ctx, level, difficulty::hard, nkx::symbol::circle_solid, "Hard");
        });
        CHECK(w.click().changed);
        CHECK(level == difficulty::hard);
        CHECK(w.f.filled_circles.size() == 1);
    }

    TEST_CASE("checkbox, radio and selectable take an alignment alone, as button does (§25.10)") {
        // The shorthand draws as the options form with the same alignment
        const auto text_x = [](auto&& draw) {
            test_support::frames f;
            f.run(test_support::no_input, [&](nkx::context_ref ctx) { nkx_row(ctx, 30, 1) { draw(ctx); } });
            REQUIRE(f.texts.size() == 1);
            return f.texts[0].x;
        };
        bool on = false;
        int selected = 1;
        CHECK(text_x([&](nkx::context_ref ctx) { (void)nkx::checkbox(ctx, nkx::align::right, on, "x"); }) ==
              text_x([&](nkx::context_ref ctx) { (void)nkx::checkbox(ctx, {.align = nkx::align::right}, on, "x"); }));
        CHECK(text_x([&](nkx::context_ref ctx) { (void)nkx::radio(ctx, nkx::align::right, selected, 1, "one"); }) ==
              text_x([&](nkx::context_ref ctx) {
                  (void)nkx::radio(ctx, {.align = nkx::align::right}, selected, 1, "one");
              }));
        CHECK(text_x([&](nkx::context_ref ctx) { (void)nkx::selectable(ctx, nkx::align::right, on, "row"); }) ==
              text_x([&](nkx::context_ref ctx) {
                  (void)nkx::selectable(ctx, {.align = nkx::align::right}, on, "row");
              }));
        CHECK(text_x([&](nkx::context_ref ctx) { (void)nkx::selectable(ctx, nkx::align::right, selected, 2, "r"); }) ==
              text_x([&](nkx::context_ref ctx) {
                  (void)nkx::selectable(ctx, {.align = nkx::align::right}, selected, 2, "r");
              }));
        // and differs from the default (left)
        CHECK(text_x([&](nkx::context_ref ctx) { (void)nkx::checkbox(ctx, nkx::align::right, on, "x"); }) >
              text_x([&](nkx::context_ref ctx) { (void)nkx::checkbox(ctx, on, "x"); }));
    }

    TEST_CASE("radio buttons over an nkx::align value: an alignment picker (§25 review)") {
        nkx::align chosen = nkx::align::left;
        frames f;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 2) {
                (void)nkx::radio(ctx, chosen, nkx::align::left, "Left");
                (void)nkx::selectable(ctx, chosen, nkx::align::right, "Right");
            }
        });
        CHECK(chosen == nkx::align::left);
    }
}
