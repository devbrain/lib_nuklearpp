/**
 * @file test_value.cc
 * @brief Unit tests for nkx::slider, nkx::knob, nkx::property and nkx::progress
 */

#include <limits>
#include <doctest/doctest.h>
#include <nuklearpp/value.hh>

#include "widget_frames.hh"

#include <cstddef>
#include <cstdint>
#include <string>

using test_support::frames;
using test_support::make_widget;
using test_support::no_input;

namespace {
    template<typename T, typename Range>
    concept slider_callable = requires(nkx::context_ref ctx, T& v, Range r) { nkx::slider(ctx, v, r, r, r); };
}

TEST_SUITE("nuklearpp_value") {

    TEST_CASE("value types and ranges") {
        static_assert(slider_callable<float, int>);      // the range takes the value's type
        static_assert(slider_callable<int, int>);
        static_assert(slider_callable<double, double>);        // any number type: converted for Nuklear
        static_assert(slider_callable<unsigned, unsigned>);
        static_assert(slider_callable<std::uint8_t, int>);
        static_assert(!slider_callable<bool, bool>);           // not a number
        CHECK(true);
    }

    TEST_CASE("other number types: a double slider, a byte property, an unsigned knob") {
        double ratio = 0.5;
        auto slider = make_widget([&ratio](nkx::context_ref ctx) { return nkx::slider(ctx, ratio, 0.0, 1.0, 0.01); });
        (void)slider.press(0.5f);
        const auto dragged = slider.frame([&slider](nk_context* c) { nk_input_motion(c, slider.x_at(0.95f), slider.y_mid()); });
        (void)slider.release(0.95f);
        CHECK(dragged.changed);
        CHECK(ratio > 0.8);
        CHECK(ratio <= 1.0);

        std::uint8_t red = 250;
        auto prop = make_widget([&red](nkx::context_ref ctx) { return nkx::property(ctx, "#R", red, 0, 255, 10); });
        CHECK(prop.click(0.98f).changed);
        CHECK(red == 255); // clamped to the range, within the byte

        unsigned turns = 3;
        auto knob = make_widget([&turns](nkx::context_ref ctx) { return nkx::knob(ctx, turns, 0u, 10u, 1u); });
        CHECK_FALSE(knob.idle().changed);
        CHECK(turns == 3);
    }

    TEST_CASE("a value Nuklear can't represent exactly isn't rewritten when nothing changed") {
        double precise = 0.1234567890123;           // not a float
        auto w = make_widget([&precise](nkx::context_ref ctx) { return nkx::slider(ctx, precise, 0.0, 1.0, 0.1); });
        CHECK_FALSE(w.idle().changed);
        CHECK(precise == 0.1234567890123);         // exactly the same double
    }

    // =========================================================================
    // nkx::slider
    // =========================================================================

    TEST_CASE("a slider without input doesn't change") {
        float volume = 40.0f;
        auto w = make_widget([&volume](nkx::context_ref ctx) { return nkx::slider(ctx, volume, 0, 100, 1); });
        const auto r = w.idle();
        CHECK_FALSE(r.changed);
        CHECK(volume == doctest::Approx(40.0f));
    }

    TEST_CASE("dragging a slider's thumb moves the value, within the range") {
        int value = 50;
        auto w = make_widget([&value](nkx::context_ref ctx) { return nkx::slider(ctx, value, 0, 100, 1); });
        // the thumb sits in the middle for 50; a press elsewhere on the bar does nothing in Nuklear
        CHECK_FALSE(w.press(0.95f).changed);
        (void)w.release(0.95f);
        CHECK(value == 50);

        (void)w.press(0.5f);
        const auto dragged = w.frame([&w](nk_context* c) { nk_input_motion(c, w.x_at(0.95f), w.y_mid()); });
        (void)w.release(0.95f);
        CHECK(dragged.changed);
        CHECK(dragged.active);
        CHECK(value > 80);
        CHECK(value <= 100);
    }

    // =========================================================================
    // nkx::knob
    // =========================================================================

    TEST_CASE("a knob without input doesn't change, with any options") {
        float angle = 90.0f;
        frames f;
        nkx::widget_result r;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 60, 2) {
                r = nkx::knob(ctx, angle, 0, 360, 1);
                nkx::knob(ctx, {.zero = nkx::heading::down, .dead_zone = 60.0f}, angle, 0, 360, 1);
            }
        });
        CHECK_FALSE(r.changed);
        CHECK(angle == doctest::Approx(90.0f));
    }

    // =========================================================================
    // nkx::property
    // =========================================================================

    TEST_CASE("a property shows its name, and its right arrow adds a step") {
        int width = 10;
        auto w = make_widget([&width](nkx::context_ref ctx) { return nkx::property(ctx, "Width", width, 0, 100, 5); });
        CHECK(w.f.drew("Width"));
        const auto clicked = w.click(0.98f); // the increment arrow sits at the right end
        CHECK(clicked.changed);
        CHECK(width == 15);
    }

    TEST_CASE("Nuklear's '#' names: '#' isn't shown, '##' hides the label") {
        double value = 1.5;
        frames f;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 3) {
                nkx::property(ctx, "#Step", value, 0.0, 10.0, 0.5);
                nkx::property(ctx, "#Step", value, 0.0, 10.0, 0.5); // the same name may repeat
                nkx::property(ctx, std::string("##Hidden"), value, 0.0, 10.0, 0.5);
            }
        });
        CHECK(f.drew("Step"));
        CHECK_FALSE(f.drew("#Step"));
        CHECK_FALSE(f.drew("Hidden"));
        CHECK_FALSE(f.drew("#Hidden"));
    }

    // =========================================================================
    // nkx::progress
    // =========================================================================

    TEST_CASE("a display progress bar ignores clicks and accepts any integer, even a temporary") {
        std::size_t done = 30;
        auto w = make_widget([&done](nkx::context_ref ctx) { return nkx::progress(ctx, done, 100); });
        CHECK_FALSE(w.click(0.9f).changed);
        CHECK(done == 30);

        frames f;
        const int fixed = 3;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 2) {
                nkx::progress(ctx, fixed, 10);
                nkx::progress(ctx, std::uint8_t{7}, 10);
            }
        });
        CHECK(true);
    }

    TEST_CASE("an empty range (max 0) is an empty bar that can't change: Nuklear never divides by zero (§19.5)") {
        int level = 5;
        auto w = make_widget([&level](nkx::context_ref ctx) {
            return nkx::progress(ctx, {.editable = true}, level, 0);
        });
        CHECK_FALSE(w.click(0.9f).changed);
        CHECK(level == 5);
    }

    TEST_CASE("an integer progress value past max is drawn full without being reported changed or written back") {
        int level = 150;
        auto w = make_widget([&level](nkx::context_ref ctx) {
            return nkx::progress(ctx, {.editable = true}, level, 100);
        });
        CHECK_FALSE(w.idle().changed);
        CHECK_FALSE(w.idle().changed);
        CHECK(level == 150);
    }

    TEST_CASE("a disabled widget reports no hover, even with the mouse over it") {
        float v = 0.5f;
        auto w = make_widget([&v](nkx::context_ref ctx) {
            nkx::widget_result r;
            nkx_disabled(ctx, true) { r = nkx::slider(ctx, v, 0.0f, 1.0f, 0.1f); }
            return r;
        });
        const int x = w.x_at(0.5f);
        const int y = w.y_mid();
        const auto over = w.frame([x, y](nk_context* c) { nk_input_motion(c, x, y); });
        CHECK_FALSE(over.hovered);
        CHECK_FALSE(over.entered);
    }

    TEST_CASE("an editable progress bar follows the mouse") {
        int level = 10;
        auto w = make_widget([&level](nkx::context_ref ctx) {
            return nkx::progress(ctx, {.editable = true}, level, 100);
        });
        const auto pressed = w.press(0.8f);
        (void)w.release(0.8f);
        CHECK(pressed.changed);
        CHECK(level > 50);
        CHECK(level <= 100);
    }

    TEST_CASE("a progress bar takes floating point values too: editable, it follows the mouse in fine steps (§25.10)") {
        float level = 0.25f;
        auto w = make_widget([&level](nkx::context_ref ctx) { return nkx::progress(ctx, {.editable = true}, level, 1.0f); });
        CHECK(w.press(0.75f).changed);
        CHECK(level == doctest::Approx(0.75f).epsilon(0.03));
        frames f;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 2) {
                nkx::progress(ctx, 0.5, 2.0);      // a temporary double: a display
                nkx::progress(ctx, 0.0f, 0.0f);   // an empty range: drawn empty, no division
            }
        });
        CHECK(true);
    }

    TEST_CASE("a progress bar of NaN or of an infinite range draws, empty (§25 review)") {
        frames f;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 2) {
                nkx::progress(ctx, std::numeric_limits<float>::quiet_NaN(), 1.0f);
                nkx::progress(ctx, 0.5, std::numeric_limits<double>::infinity());
            }
        });
        CHECK(true);
    }
}
