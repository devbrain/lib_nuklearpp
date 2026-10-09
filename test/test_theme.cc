/**
 * @file test_theme.cc
 * @brief Unit tests for nkx::set_theme, nkx::theme_colors and nkx::set_style_colors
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
        static_assert(static_cast<std::size_t>(nkx::style_color::text) == NK_COLOR_TEXT);
        static_assert(static_cast<std::size_t>(nkx::style_color::knob_cursor_active) == NK_COLOR_KNOB_CURSOR_ACTIVE);

        constexpr nkx::color_table dracula = nkx::theme_colors(nkx::theme_preset::dracula);
        static_assert(dracula[nkx::style_color::window].r == 40);   // style.c: background (40, 42, 54)
        static_assert(dracula[nkx::style_color::window].b == 54);
        static_assert(dracula[nkx::style_color::button_active].r == 189); // purple
        static_assert(nkx::theme_colors(nkx::theme_preset::catppuccin_mocha)[nkx::style_color::text].g == 214);
        CHECK(true);
    }

    TEST_CASE("theme_preset::standard is Nuklear's default style") {
        frames f;
        nkx::context_ref ctx(&f.ctx);
        nkx::set_theme(ctx, nkx::theme_preset::dracula);
        nkx::set_theme(ctx, nkx::theme_preset::standard);
        const struct nk_style themed = nkx::style(ctx);
        nk_style_default(&f.ctx);
        const struct nk_style& standard = nkx::style(ctx);
        CHECK(same(themed.text.color, standard.text.color));
        CHECK(same(themed.window.fixed_background.data.color, standard.window.fixed_background.data.color));
        CHECK(same(themed.button.normal.data.color, standard.button.normal.data.color));
    }

    TEST_CASE("set_theme applies the theme's colors to the style") {
        frames f;
        nkx::context_ref ctx(&f.ctx);
        for (const nkx::theme_preset t : {nkx::theme_preset::white, nkx::theme_preset::red, nkx::theme_preset::blue, nkx::theme_preset::dark, nkx::theme_preset::dracula,
                                  nkx::theme_preset::catppuccin_latte, nkx::theme_preset::catppuccin_frappe,
                                  nkx::theme_preset::catppuccin_macchiato, nkx::theme_preset::catppuccin_mocha}) {
            nkx::set_theme(ctx, t);
            const nkx::color_table colors = nkx::theme_colors(t);
            CHECK(same(nkx::style(ctx).text.color, colors[nkx::style_color::text]));
            CHECK(same(nkx::style(ctx).window.fixed_background.data.color, colors[nkx::style_color::window]));
            CHECK(same(nkx::style(ctx).button.normal.data.color, colors[nkx::style_color::button]));
            CHECK(same(nkx::style(ctx).chart.selected_color, colors[nkx::style_color::chart_color_highlight]));
        }
    }

    TEST_CASE("set_style_colors applies a changed table") {
        frames f;
        nkx::context_ref ctx(&f.ctx);
        nkx::color_table colors = nkx::theme_colors(nkx::theme_preset::catppuccin_mocha);
        colors[nkx::style_color::button] = nk_rgb(60, 60, 90);
        nkx::set_style_colors(ctx, colors);
        CHECK(same(nkx::style(ctx).button.normal.data.color, nk_rgb(60, 60, 90)));
        CHECK(same(nkx::style(ctx).text.color, colors[nkx::style_color::text]));
    }

    TEST_CASE("a theme resets the whole style but keeps the font") {
        frames f;
        nkx::context_ref ctx(&f.ctx);
        const float default_rounding = nkx::style(ctx).button.rounding;
        nkx::style(ctx).button.rounding = default_rounding + 7.0f;
        const struct nk_user_font* font = nkx::style(ctx).font;
        nkx::set_theme(ctx, nkx::theme_preset::dark);
        CHECK(nkx::style(ctx).button.rounding == doctest::Approx(default_rounding));
        CHECK(nkx::style(ctx).font == font);
    }
}
