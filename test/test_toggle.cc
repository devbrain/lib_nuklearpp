/**
 * @file test_toggle.cc
 * @brief Unit tests for nk::checkbox, nk::radio and nk::selectable
 */

#include <doctest/doctest.h>
#include <nuklearpp/toggle.hh>
#include <nuklearpp/window.hh>

#include "widget_frames.hh"

#include <type_traits>

using test_support::frames;
using test_support::make_widget;
using test_support::no_input;

namespace {
    enum class difficulty { easy, normal, hard };

    template<typename... Args>
    concept checkbox_callable = requires(nk::context_ref ctx, Args&... args) { nk::checkbox(ctx, args...); };

    template<typename... Args>
    concept selectable_callable = requires(nk::context_ref ctx, Args&... args) { nk::selectable(ctx, args...); };
}

TEST_SUITE("nuklearpp_toggle") {

    TEST_CASE("results are widget_result, testing as changed") {
        static_assert(std::is_constructible_v<bool, nk::widget_result>);
        static_assert(!std::is_convertible_v<nk::widget_result, bool>);
        static_assert(checkbox_callable<bool, const char*>);
        static_assert(!checkbox_callable<int, const char*>);    // the value must be a bool
        static_assert(selectable_callable<bool, const char*>);  // on/off
        static_assert(selectable_callable<int, int, const char*>); // single selection
        CHECK(true);
    }

    // =========================================================================
    // nk::checkbox
    // =========================================================================

    TEST_CASE("checkbox flips its bool on click") {
        bool value = false;
        auto w = make_widget([&value](nk::context_ref ctx) { return nk::checkbox(ctx, value, "Check"); });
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
        auto w = make_widget([&value](nk::context_ref ctx) {
            nk::widget_result r;
            nk_disabled(ctx) { r = nk::checkbox(ctx, value, "Check"); }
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
        f.run(no_input, [&](nk::context_ref ctx) {
            nk_row(ctx, 30, 1) { nk::checkbox(ctx, value, "Item ", 3); }
        });
        REQUIRE(f.drew("Item 3"));
        box_left_text = f.texts[0].x;
        f.run(no_input, [&](nk::context_ref ctx) {
            nk_row(ctx, 30, 1) { nk::checkbox(ctx, {.box_right = true}, value, "Item ", 3); }
        });
        REQUIRE(f.drew("Item 3"));
        box_right_text = f.texts[0].x;
        CHECK(box_right_text < box_left_text);
    }

    TEST_CASE("a flags checkbox flips one bit and leaves the others") {
        nk::flags<nk::window_flags> wflags = nk::window_flags::title | nk::window_flags::movable;
        auto w = make_widget([&wflags](nk::context_ref ctx) {
            return nk::checkbox(ctx, wflags, nk::window_flags::border, "Border");
        });
        CHECK(w.click().changed);
        CHECK(wflags == (nk::window_flags::title | nk::window_flags::movable | nk::window_flags::border));
        (void)w.click();
        CHECK(wflags == (nk::window_flags::title | nk::window_flags::movable));
    }

    // =========================================================================
    // nk::radio
    // =========================================================================

    TEST_CASE("radio selects its value, and clicking it again keeps it selected") {
        difficulty selected = difficulty::easy;
        auto w = make_widget([&selected](nk::context_ref ctx) {
            return nk::radio(ctx, selected, difficulty::hard, "Hard");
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
        nk::widget_result easy;
        nk::widget_result normal;
        f.run(no_input, [&](nk::context_ref ctx) {
            nk_row(ctx, 30, 2) {
                easy = nk::radio(ctx, selected, difficulty::easy, "Easy");
                normal = nk::radio(ctx, {.box_right = true}, selected, difficulty::normal, "Normal");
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
        auto w = make_widget([&on](nk::context_ref ctx) { return nk::radio(ctx, on, true, "On"); });
        (void)w.click();
        CHECK(on);

        std::size_t index = 0;
        auto w2 = make_widget([&index](nk::context_ref ctx) { return nk::radio(ctx, index, 2, "Third"); });
        (void)w2.click();
        CHECK(index == 2);
    }

    // =========================================================================
    // nk::selectable
    // =========================================================================

    TEST_CASE("a bool selectable flips on click") {
        bool grid = false;
        auto w = make_widget([&grid](nk::context_ref ctx) { return nk::selectable(ctx, grid, "Grid"); });
        CHECK(w.click().changed);
        CHECK(grid);
        (void)w.click();
        CHECK_FALSE(grid);
    }

    TEST_CASE("a single-selection selectable selects its value and keeps it") {
        int selected = 0;
        auto w = make_widget([&selected](nk::context_ref ctx) {
            return nk::selectable(ctx, {.align = nk::align::right}, selected, 3, "Row ", 3);
        });
        CHECK(w.click().changed);
        CHECK(selected == 3);
        CHECK_FALSE(w.click().changed);
        CHECK(selected == 3);
        CHECK(w.f.drew("Row 3"));
    }
}
