/**
 * @file test_style.cc
 * @brief Unit tests for nk::style, style items, nk::style_override, nk::style_scope, nk::disabled
 *        and the button trigger setting
 */

#include <doctest/doctest.h>
#include <nuklearpp/style.hh>
#include <nuklearpp/layout.hh>

#include <cstdint>
#include <type_traits>

namespace {
    nk_user_font make_font() {
        nk_user_font font{};
        font.height = 12.0f;
        font.width = [](nk_handle, float, const char*, int len) -> float {
            return static_cast<float>(len) * 8.0f;
        };
        return font;
    }

    // A context that runs whole frames: input first, then one 408x600 window
    struct frames {
        nk_user_font font = make_font();
        nk_context ctx{};

        frames() { nk_init_default(&ctx, &font); }
        ~frames() { nk_free(&ctx); }

        frames(const frames&) = delete;
        frames& operator=(const frames&) = delete;

        [[nodiscard]] nk::context_ref ref() noexcept { return nk::context_ref(&ctx); }

        template<typename Input, typename Body>
        void run(Input&& input, Body&& body) {
            nk_input_begin(&ctx);
            input(&ctx);
            nk_input_end(&ctx);
            if (nk_begin(&ctx, "Style", nk_rect(0, 0, 408, 600), 0)) {
                body(ref());
            }
            nk_end(&ctx);
            nk_clear(&ctx);
        }
    };

    constexpr auto no_input = [](nk_context*) {};

    bool same_color(struct nk_color a, struct nk_color b) {
        return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
    }

    struct my_color {
        std::uint8_t r, g, b, a;
    };

    /// Clicks once at the center of the first button and reports on which frames it fired
    struct click_result {
        bool fired_on_press;
        bool fired_on_release;
    };

    template<typename Button>
    click_result click_first_button(Button&& button) {
        frames f;
        struct nk_rect bounds{};
        f.run(no_input, [&](nk::context_ref ctx) {
            nk_row(ctx, 30, 1) {
                bounds = nk::next_widget_bounds(ctx);
                (void)button(ctx);
            }
        });
        const int x = static_cast<int>(bounds.x + bounds.w / 2);
        const int y = static_cast<int>(bounds.y + bounds.h / 2);

        click_result result{false, false};
        f.run([&](nk_context* c) {
            nk_input_motion(c, x, y);
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
        }, [&](nk::context_ref ctx) {
            nk_row(ctx, 30, 1) { result.fired_on_press = button(ctx); }
        });
        f.run([&](nk_context* c) {
            nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false);
        }, [&](nk::context_ref ctx) {
            nk_row(ctx, 30, 1) { result.fired_on_release = button(ctx); }
        });
        return result;
    }
}

TEST_SUITE("nuklearpp_style") {

    // =========================================================================
    // Access and style items
    // =========================================================================

    TEST_CASE("style() is the context's nk_style") {
        frames f;
        CHECK(&nk::style(f.ref()) == &f.ctx.style);
        nk::style(f.ref()).button.rounding = 7.0f;
        CHECK(f.ctx.style.button.rounding == doctest::Approx(7.0f));
    }

    TEST_CASE("style items") {
        constexpr struct nk_style_item red = nk::item(nk_color{255, 0, 0, 255});
        static_assert(red.type == NK_STYLE_ITEM_COLOR);
        CHECK(same_color(red.data.color, nk_rgb(255, 0, 0)));
        CHECK(same_color(nk::item(my_color{1, 2, 3, 4}).data.color, nk_rgba(1, 2, 3, 4)));

        static_assert(nk::item_hide.type == NK_STYLE_ITEM_COLOR);
        CHECK(nk::item_hide.data.color.a == 0);

        struct nk_image img = nk_image_id(42);
        const struct nk_style_item image_item = nk::item(img);
        CHECK(image_item.type == NK_STYLE_ITEM_IMAGE);
        CHECK(image_item.data.image.handle.id == 42);

        const struct nk_style_item slice_item = nk::item(nk_nine_slice_id(7, 1, 2, 3, 4));
        CHECK(slice_item.type == NK_STYLE_ITEM_NINE_SLICE);
        CHECK(slice_item.data.slice.l == 1);
    }

    // =========================================================================
    // nk::style_override
    // =========================================================================

    TEST_CASE("style_override: accepted values") {
        using float_override = nk::style_override<float>;
        using color_override = nk::style_override<struct nk_color>;
        using item_override = nk::style_override<struct nk_style_item>;
        using bool_override = nk::style_override<nk_bool>;
        using vec_override = nk::style_override<struct nk_vec2>;

        static_assert(std::is_constructible_v<float_override, float&, float>);
        static_assert(!std::is_constructible_v<float_override, float&, double>); // must match exactly
        static_assert(!std::is_constructible_v<float_override, float&, int>);
        static_assert(std::is_constructible_v<color_override, struct nk_color&, my_color>);
        static_assert(!std::is_constructible_v<color_override, struct nk_color&, float>);
        static_assert(std::is_constructible_v<item_override, struct nk_style_item&, struct nk_color>);
        static_assert(std::is_constructible_v<item_override, struct nk_style_item&, my_color>);
        static_assert(!std::is_constructible_v<item_override, struct nk_style_item&, float>);
        static_assert(std::is_constructible_v<bool_override, nk_bool&, bool>);
        static_assert(std::is_constructible_v<vec_override, struct nk_vec2&, struct nk_vec2>);
        static_assert(!std::is_copy_constructible_v<float_override>);
        CHECK(true);
    }

    TEST_CASE("style_override sets a field and restores it") {
        frames f;
        auto& s = nk::style(f.ref());
        const float rounding = s.button.rounding;
        const struct nk_color text = s.text.color;
        {
            nk::style_override r(s.button.rounding, 9.0f);
            nk::style_override t(s.text.color, my_color{10, 20, 30, 255});
            nk::style_override bg(s.button.normal, nk_rgb(1, 2, 3));
            nk::style_override buttons(s.scrollv.show_buttons, true);
            CHECK(s.button.rounding == doctest::Approx(9.0f));
            CHECK(same_color(s.text.color, nk_rgb(10, 20, 30)));
            CHECK(s.button.normal.type == NK_STYLE_ITEM_COLOR);
            CHECK(same_color(s.button.normal.data.color, nk_rgb(1, 2, 3)));
            CHECK(s.scrollv.show_buttons == nk_true);
        }
        CHECK(s.button.rounding == doctest::Approx(rounding));
        CHECK(same_color(s.text.color, text));
    }

    TEST_CASE("nested overrides of the same field restore in order") {
        frames f;
        float& rounding = nk::style(f.ref()).button.rounding;
        const float original = rounding;
        {
            nk::style_override outer(rounding, 1.0f);
            {
                nk::style_override inner(rounding, 2.0f);
                CHECK(rounding == doctest::Approx(2.0f));
            }
            CHECK(rounding == doctest::Approx(1.0f));
        }
        CHECK(rounding == doctest::Approx(original));
    }

    TEST_CASE("nk_style_override block, and its effect on drawing") {
        frames f;
        struct nk_color drawn{};
        const struct nk_color original = f.ctx.style.text.color;
        nk_input_begin(&f.ctx);
        nk_input_end(&f.ctx);
        if (nk_begin(&f.ctx, "Style", nk_rect(0, 0, 408, 600), 0)) {
            nk_style_override(nk::style(f.ref()).text.color, nk_rgb(200, 10, 10)) {
                nk_row(f.ref(), 30, 1) { nk_label(&f.ctx, "red", NK_TEXT_LEFT); }
            }
        }
        nk_end(&f.ctx);
        const struct nk_command* cmd = nullptr;
        nk_foreach(cmd, &f.ctx) {
            if (cmd->type == NK_COMMAND_TEXT) {
                drawn = reinterpret_cast<const struct nk_command_text*>(cmd)->foreground;
            }
        }
        nk_clear(&f.ctx);
        CHECK(same_color(drawn, nk_rgb(200, 10, 10)));
        CHECK(same_color(f.ctx.style.text.color, original));
    }

    // =========================================================================
    // nk::style_scope
    // =========================================================================

    TEST_CASE("style_scope sets several fields and restores them all") {
        frames f;
        auto& mb = nk::style(f.ref()).menu_button;
        const struct nk_style_item normal = mb.normal;
        const struct nk_color text_normal = mb.text_normal;
        const float rounding = mb.rounding;
        {
            nk::style_scope s;
            s.set(mb.normal, mb.active)
             .set(mb.text_normal, nk_rgb(255, 255, 255))
             .set_if(false, mb.rounding, 5.0f)
             .set_if(true, mb.border, 3.0f);
            CHECK(mb.normal.type == mb.active.type);
            CHECK(same_color(mb.text_normal, nk_rgb(255, 255, 255)));
            CHECK(mb.rounding == doctest::Approx(rounding)); // set_if(false) changed nothing
            CHECK(mb.border == doctest::Approx(3.0f));
        }
        CHECK(mb.normal.type == normal.type);
        CHECK(same_color(mb.normal.data.color, normal.data.color));
        CHECK(same_color(mb.text_normal, text_normal));
    }

    TEST_CASE("style_scope: the same field twice still restores the original") {
        frames f;
        float& spacing = nk::style(f.ref()).window.spacing.y;
        const float original = spacing;
        {
            nk::style_scope s;
            s.set(spacing, 1.0f).set(spacing, 2.0f);
            CHECK(spacing == doctest::Approx(2.0f));
        }
        CHECK(spacing == doctest::Approx(original));
    }

    TEST_CASE("style_scope fits the common field types") {
        static_assert(sizeof(struct nk_style_item) <= nk::style_scope::max_field_size);
        static_assert(sizeof(struct nk_vec2) <= nk::style_scope::max_field_size);
        static_assert(sizeof(const struct nk_user_font*) <= nk::style_scope::max_field_size);
        CHECK(true);
    }

    // =========================================================================
    // Button trigger and nk::disabled
    // =========================================================================

    TEST_CASE("buttons fire on release by default, on press with NUKLEARPP_BUTTON_TRIGGER_ON_RELEASE=OFF") {
        const click_result r = click_first_button([](nk::context_ref ctx) {
            return nk_button_label(ctx.native(), "OK") != 0;
        });
#ifdef NK_BUTTON_TRIGGER_ON_RELEASE
        CHECK_FALSE(r.fired_on_press);
        CHECK(r.fired_on_release);
#else
        CHECK(r.fired_on_press);
        CHECK_FALSE(r.fired_on_release);
#endif
    }

    TEST_CASE("a disabled button ignores the click") {
        const click_result r = click_first_button([](nk::context_ref ctx) {
            bool fired = false;
            nk_disabled(ctx) {
                fired = nk_button_label(ctx.native(), "OK") != 0;
            }
            return fired;
        });
        CHECK_FALSE(r.fired_on_press);
        CHECK_FALSE(r.fired_on_release);
    }

    TEST_CASE("disabled(ctx, false) does nothing") {
        const click_result r = click_first_button([](nk::context_ref ctx) {
            bool fired = false;
            nk_disabled(ctx, false) {
                fired = nk_button_label(ctx.native(), "OK") != 0;
            }
            return fired;
        });
        CHECK((r.fired_on_press || r.fired_on_release));
    }

    TEST_CASE("nested disabled blocks: only the outermost one re-enables") {
        frames f;
        bool after_inner = false;
        bool inside_group = false;
        bool after_outer = true;
        f.run(no_input, [&](nk::context_ref ctx) {
            {
                nk::disabled outer(ctx);
                {
                    nk::disabled inner(ctx);
                }
                after_inner = ctx.native()->current->widgets_disabled != 0;
                nk_row(ctx, 100, 1) {
                    nk_group(ctx, "group") {
                        inside_group = ctx.native()->current->widgets_disabled != 0;
                    }
                }
            }
            after_outer = ctx.native()->current->widgets_disabled != 0;
        });
        CHECK(after_inner);
        CHECK(inside_group);
        CHECK_FALSE(after_outer);
    }

    TEST_CASE("disabled widgets are dimmed") {
        frames f;
        float inside = 1.0f;
        f.run(no_input, [&](nk::context_ref ctx) {
            nk_disabled(ctx) {
                inside = nk::style(ctx).button.color_factor_text;
            }
        });
        CHECK(inside == doctest::Approx(f.ctx.style.button.disabled_factor));
        CHECK(f.ctx.style.button.color_factor_text == doctest::Approx(1.0f));
    }
}
