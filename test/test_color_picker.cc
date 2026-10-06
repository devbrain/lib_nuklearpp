/**
 * @file test_color_picker.cc
 * @brief Unit tests for nkx::color_picker, color write-back and nkx::rule
 */

#include <doctest/doctest.h>
#include <nuklearpp/color_picker.hh>
#include <nuklearpp/rule.hh>

#include "widget_frames.hh"

#include <cstdint>

using test_support::frames;
using test_support::no_input;

namespace {
    struct rgba_u8 { std::uint8_t r, g, b, a; };
    struct rgb_float { float r, g, b; };
    struct full_rgba_int { int red, green, blue, alpha; };
    struct getters_only {
        [[nodiscard]] float r() const { return 1; }
        [[nodiscard]] float g() const { return 0; }
        [[nodiscard]] float b() const { return 0; }
    };

    /// Presses at (x, y) inside the picker's cell; returns the result of the press frame
    template<typename Color>
    nkx::widget_result press_picker(Color& color, const nkx::color_picker_options& options, float fx, float fy,
                                   bool from_right = false) {
        frames f;
        struct nk_rect cell{};
        nkx::widget_result result;
        auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 120, 1, 200.0f) { result = nkx::color_picker(ctx, options, color); cell = result.bounds; }
        };
        f.run(no_input, body);
        const int x = static_cast<int>(from_right ? cell.x + cell.w - fx : cell.x + fx);
        const int y = static_cast<int>(cell.y + fy * cell.h);
        f.run([=](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
        }, body);
        return result;
    }
}

TEST_SUITE("nuklearpp_color_picker") {

    TEST_CASE("which color types can be written back") {
        static_assert(nkx::detail::writable_color<struct nk_color>);
        static_assert(nkx::detail::writable_color<struct nk_colorf>);
        static_assert(nkx::detail::writable_color<rgba_u8>);
        static_assert(nkx::detail::writable_color<rgb_float>);
        static_assert(nkx::detail::writable_color<full_rgba_int>);
        static_assert(!nkx::detail::writable_color<getters_only>);
        static_assert(!nkx::detail::writable_color<const struct nk_color>);
        CHECK(true);
    }

    TEST_CASE("write-back keeps byte colors exact and fills each channel type") {
        struct nk_color c{12, 200, 255, 7};
        nkx::detail::assign_color(c, nkx::detail::to_nk_colorf(c));
        CHECK(c.r == 12);
        CHECK(c.g == 200);
        CHECK(c.b == 255);
        CHECK(c.a == 7);

        rgb_float f{};
        nkx::detail::assign_color(f, nk_colorf{0.25f, 0.5f, 1.0f, 0.0f});
        CHECK(f.r == doctest::Approx(0.25f));
        CHECK(f.b == doctest::Approx(1.0f));

        full_rgba_int i{};
        nkx::detail::assign_color(i, nk_colorf{1.0f, 0.0f, 0.5f, 1.0f});
        CHECK(i.red == 255);
        CHECK(i.blue == 128);
        CHECK(i.alpha == 255);
    }

    TEST_CASE("the saturation/value square: its top-left corner is white") {
        struct nk_color color{255, 0, 0, 255};
        const auto r = press_picker(color, {}, 1.0f, 0.0f);
        CHECK(r.changed);
        CHECK(r.active);
        CHECK(color.r == 255);
        CHECK(color.g > 250);
        CHECK(color.b > 250);
    }

    TEST_CASE("the alpha bar: shown by default for colors with alpha, optional") {
        const float bar = 6.0f; // half the font height from the right edge: inside the alpha bar
        struct nk_colorf with_alpha{1, 0, 0, 1};
        const auto r = press_picker(with_alpha, {}, bar, 0.99f, true);
        CHECK(r.changed);
        CHECK(with_alpha.a < 0.05f);

        struct nk_colorf no_alpha{1, 0, 0, 1};
        const auto r2 = press_picker(no_alpha, {.alpha = false}, bar, 0.99f, true);
        CHECK_FALSE(r2.changed);
        CHECK(no_alpha.a == doctest::Approx(1.0f));

        rgb_float rgb{1, 0, 0}; // no alpha channel: no alpha bar
        const auto r3 = press_picker(rgb, {}, bar, 0.99f, true);
        CHECK_FALSE(r3.changed);
    }

    TEST_CASE("a rule fills its cell, in the border color by default") {
        frames f;
        struct nk_rect cell{};
        nkx::display_result shown{};
        bool found_default = false;
        bool found_custom = false;
        nk_input_begin(&f.ctx);
        nk_input_end(&f.ctx);
        if (nk_begin(&f.ctx, "Widgets", nk_rect(0, 0, 408, 600), 0)) {
            const nkx::context_ref ctx(&f.ctx);
            nkx_row(ctx, 4, 1) { cell = nkx::next_widget_bounds(ctx); shown = nkx::rule(ctx); }
            nkx_row(ctx, 4, 1) { nkx::rule(ctx, {.color = nk_rgb(1, 2, 3), .rounded = true}); }
        }
        nk_end(&f.ctx);
        const struct nk_color border = f.ctx.style.window.border_color;
        const struct nk_command* cmd = nullptr;
        nk_foreach(cmd, &f.ctx) {
            if (cmd->type == NK_COMMAND_RECT_FILLED) {
                const auto* r = reinterpret_cast<const struct nk_command_rect_filled*>(cmd);
                if (r->color.r == border.r && r->color.g == border.g && r->color.b == border.b &&
                    r->x == static_cast<short>(cell.x) && r->w == static_cast<unsigned short>(cell.w)) {
                    found_default = true;
                }
                if (r->color.r == 1 && r->color.g == 2 && r->color.b == 3) {
                    found_custom = r->rounding > 0;
                }
            }
        }
        // Its cell comes back, as a label's does
        CHECK(shown.bounds.x == doctest::Approx(cell.x));
        CHECK(shown.bounds.w == doctest::Approx(cell.w));
        CHECK(shown.bounds.y == doctest::Approx(cell.y));
        CHECK(shown.bounds.h == doctest::Approx(4)); // the row's height is its thickness
        nk_clear(&f.ctx);
        CHECK(found_default);
        CHECK(found_custom);
    }
}
