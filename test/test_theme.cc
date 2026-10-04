/**
 * @file test_theme.cc
 * @brief Unit tests for nk::set_theme, nk::theme_colors and nk::set_style_colors
 */

#include <doctest/doctest.h>
#include <nuklearpp/style.hh>
#include <nuklearpp/theme.hh>

#include "widget_frames.hh"

#include <cstddef>

using test_support::frames;

namespace {
    [[nodiscard]] bool same(struct nk_color a, struct nk_color b) {
        return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
    }
}

TEST_SUITE("nuklearpp_theme") {

    TEST_CASE("style_color mirrors nk_style_colors; the tables are usable at compile time") {
        static_assert(NK_COLOR_COUNT == 32);
        static_assert(static_cast<std::size_t>(nk::style_color::text) == NK_COLOR_TEXT);
        static_assert(static_cast<std::size_t>(nk::style_color::knob_cursor_active) == NK_COLOR_KNOB_CURSOR_ACTIVE);

        constexpr nk::color_table dracula = nk::theme_colors(nk::theme::dracula);
        static_assert(dracula[nk::style_color::window].r == 40);   // style.c: background (40, 42, 54)
        static_assert(dracula[nk::style_color::window].b == 54);
        static_assert(dracula[nk::style_color::button_active].r == 189); // purple
        static_assert(nk::theme_colors(nk::theme::catppuccin_mocha)[nk::style_color::text].g == 214);
        CHECK(true);
    }

    TEST_CASE("theme::standard is Nuklear's default style") {
        frames f;
        nk::context_ref ctx(&f.ctx);
        nk::set_theme(ctx, nk::theme::dracula);
        nk::set_theme(ctx, nk::theme::standard);
        const struct nk_style themed = nk::style(ctx);
        nk_style_default(&f.ctx);
        const struct nk_style& standard = nk::style(ctx);
        CHECK(same(themed.text.color, standard.text.color));
        CHECK(same(themed.window.fixed_background.data.color, standard.window.fixed_background.data.color));
        CHECK(same(themed.button.normal.data.color, standard.button.normal.data.color));
    }

    TEST_CASE("set_theme applies the theme's colors to the style") {
        frames f;
        nk::context_ref ctx(&f.ctx);
        for (const nk::theme t : {nk::theme::white, nk::theme::red, nk::theme::blue, nk::theme::dark, nk::theme::dracula,
                                  nk::theme::catppuccin_latte, nk::theme::catppuccin_frappe,
                                  nk::theme::catppuccin_macchiato, nk::theme::catppuccin_mocha}) {
            nk::set_theme(ctx, t);
            const nk::color_table colors = nk::theme_colors(t);
            CHECK(same(nk::style(ctx).text.color, colors[nk::style_color::text]));
            CHECK(same(nk::style(ctx).window.fixed_background.data.color, colors[nk::style_color::window]));
            CHECK(same(nk::style(ctx).button.normal.data.color, colors[nk::style_color::button]));
            CHECK(same(nk::style(ctx).chart.selected_color, colors[nk::style_color::chart_color_highlight]));
        }
    }

    TEST_CASE("set_style_colors applies a changed table") {
        frames f;
        nk::context_ref ctx(&f.ctx);
        nk::color_table colors = nk::theme_colors(nk::theme::catppuccin_mocha);
        colors[nk::style_color::button] = nk_rgb(60, 60, 90);
        nk::set_style_colors(ctx, colors);
        CHECK(same(nk::style(ctx).button.normal.data.color, nk_rgb(60, 60, 90)));
        CHECK(same(nk::style(ctx).text.color, colors[nk::style_color::text]));
    }

    TEST_CASE("a theme resets the whole style but keeps the font") {
        frames f;
        nk::context_ref ctx(&f.ctx);
        const float default_rounding = nk::style(ctx).button.rounding;
        nk::style(ctx).button.rounding = default_rounding + 7.0f;
        const struct nk_user_font* font = nk::style(ctx).font;
        nk::set_theme(ctx, nk::theme::dark);
        CHECK(nk::style(ctx).button.rounding == doctest::Approx(default_rounding));
        CHECK(nk::style(ctx).font == font);
    }
}
