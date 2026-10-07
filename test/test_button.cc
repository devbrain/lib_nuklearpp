/**
 * @file test_button.cc
 * @brief Unit tests for nkx::button and nkx::color_button
 */

#include <doctest/doctest.h>
#include <nuklearpp/button.hh>

#include <cstdint>
#include <string>
#include <type_traits>
#include <vector>

namespace {
    nk_user_font make_font() {
        nk_user_font font{};
        font.height = 12.0f;
        font.width = [](nk_handle, float, const char*, int len) -> float {
            return static_cast<float>(len) * 8.0f;
        };
        return font;
    }

    struct drawn_text {
        std::string text;
        float x;
    };

    // A context that runs whole frames: input first, then one 408x600 window
    struct frames {
        nk_user_font font = make_font();
        nk_context ctx{};
        std::vector<drawn_text> texts;          ///< text drawn by the last frame
        std::vector<struct nk_color> fills;     ///< filled rectangles of the last frame

        frames() { nk_init_default(&ctx, &font); }
        ~frames() { nk_free(&ctx); }

        frames(const frames&) = delete;
        frames& operator=(const frames&) = delete;

        template<typename Input, typename Body>
        void run(Input&& input, Body&& body) {
            nk_input_begin(&ctx);
            input(&ctx);
            nk_input_end(&ctx);
            if (nk_begin(&ctx, "Buttons", nk_rect(0, 0, 408, 600), 0)) {
                body(nkx::context_ref(&ctx));
            }
            nk_end(&ctx);

            texts.clear();
            fills.clear();
            const struct nk_command* cmd = nullptr;
            nk_foreach(cmd, &ctx) {
                if (cmd->type == NK_COMMAND_TEXT) {
                    const auto* t = reinterpret_cast<const struct nk_command_text*>(cmd);
                    texts.push_back({std::string(t->string, static_cast<std::size_t>(t->length)),
                                     static_cast<float>(t->x)});
                } else if (cmd->type == NK_COMMAND_RECT_FILLED) {
                    fills.push_back(reinterpret_cast<const struct nk_command_rect_filled*>(cmd)->color);
                }
            }
            nk_clear(&ctx);
        }
    };

    constexpr auto no_input = [](nk_context*) {};

    /// Runs `button` alone in a row each frame, with the mouse at the center of its cell
    template<typename Button>
    struct one_button {
        frames f;
        Button button;
        int x = 0;
        int y = 0;

        explicit one_button(Button b) : button(std::move(b)) {
            struct nk_rect bounds{};
            f.run(no_input, [&](nkx::context_ref ctx) {
                nkx_row(ctx, 30, 1) {
                    bounds = nkx::next_widget_bounds(ctx);
                    (void)button(ctx);
                }
            });
            x = static_cast<int>(bounds.x + bounds.w / 2);
            y = static_cast<int>(bounds.y + bounds.h / 2);
        }

        template<typename Input>
        nkx::button_result frame(Input&& input) {
            nkx::button_result result;
            f.run(std::forward<Input>(input), [&](nkx::context_ref ctx) {
                nkx_row(ctx, 30, 1) { result = button(ctx); }
            });
            return result;
        }

        nkx::button_result hover() { return frame([this](nk_context* c) { nk_input_motion(c, x, y); }); }
        nkx::button_result press() {
            return frame([this](nk_context* c) {
                nk_input_motion(c, x, y);
                nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true);
            });
        }
        nkx::button_result hold() { return frame(no_input); }
        nkx::button_result release() {
            return frame([this](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); });
        }
        nkx::button_result move_away() { return frame([](nk_context* c) { nk_input_motion(c, 5, 590); }); }
    };

    template<typename Button>
    one_button<Button> make(Button b) {
        return one_button<Button>(std::move(b));
    }

    struct my_color {
        std::uint8_t r, g, b, a;
    };

    bool same_color(struct nk_color a, struct nk_color b) {
        return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
    }

    float text_x(const std::vector<drawn_text>& texts, const std::string& text) {
        for (const auto& t : texts) {
            if (t.text == text) {
                return t.x;
            }
        }
        FAIL("text not drawn: " << text);
        return 0.0f;
    }
}

TEST_SUITE("nuklearpp_button") {

    // =========================================================================
    // Compile-time properties
    // =========================================================================

    TEST_CASE("button_result tests as clicked, but doesn't convert to bool or int implicitly") {
        static_assert(std::is_constructible_v<bool, nkx::button_result>);
        static_assert(!std::is_convertible_v<nkx::button_result, bool>);
        static_assert(!std::is_convertible_v<nkx::button_result, int>);
        constexpr nkx::button_result clicked{.clicked = true};
        static_assert(static_cast<bool>(clicked));
        static_assert(!static_cast<bool>(nkx::button_result{.hovered = true}));
        CHECK(true);
    }

    TEST_CASE("an icon's position among the arguments") {
        using nkx::detail::find_icon;
        using nkx::detail::icon_position;
        static_assert(find_icon<const char*>() == icon_position::none);
        static_assert(find_icon<nkx::symbol>() == icon_position::first);
        static_assert(find_icon<nkx::symbol, const char*>() == icon_position::first);
        static_assert(find_icon<const char*, int, nkx::symbol>() == icon_position::last);
        static_assert(find_icon<struct nk_image>() == icon_position::first);       // images are icons too
        static_assert(find_icon<const char*, struct nk_image>() == icon_position::last);
        // an icon in the middle, or two icons, are compile errors
        CHECK(true);
    }

    // =========================================================================
    // Firing
    // =========================================================================

    TEST_CASE("a button fires once, on release by default") {
        auto b = make([](nkx::context_ref ctx) { return nkx::button(ctx, "OK"); });
        const auto pressed = b.press();
        const auto released = b.release();
        const auto after = b.hold();
#ifdef NK_BUTTON_TRIGGER_ON_RELEASE
        CHECK_FALSE(pressed.clicked);
        CHECK(released.clicked);
#else
        CHECK(pressed.clicked);
        CHECK_FALSE(released.clicked);
#endif
        CHECK(pressed.active); // held down
        CHECK_FALSE(after.clicked);
    }

    TEST_CASE("trigger::press fires on the press only") {
        auto b = make([](nkx::context_ref ctx) { return nkx::button(ctx, {.trigger = nkx::trigger::press}, "Fire"); });
        CHECK(b.press().clicked);
        CHECK_FALSE(b.hold().clicked);
        CHECK_FALSE(b.release().clicked);
    }

#ifdef NK_BUTTON_TRIGGER_ON_RELEASE
    TEST_CASE("trigger::release equals the default release build") {
        auto b = make([](nkx::context_ref ctx) { return nkx::button(ctx, {.trigger = nkx::trigger::release}, "OK"); });
        CHECK_FALSE(b.press().clicked);
        CHECK(b.release().clicked);
    }

    TEST_CASE("pressing over the button and releasing elsewhere cancels the click") {
        auto b = make([](nkx::context_ref ctx) { return nkx::button(ctx, "OK"); });
        (void)b.press();
        (void)b.move_away();
        const auto released = b.frame([](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, 5, 590, nk_false); });
        CHECK_FALSE(released.clicked);
    }
#endif

    TEST_CASE("repeat fires every frame while held") {
        auto b = make([](nkx::context_ref ctx) { return nkx::button(ctx, {.repeat = true}, nkx::symbol::plus); });
        CHECK(b.press().clicked);
        CHECK(b.hold().clicked);
        CHECK(b.hold().clicked);
        CHECK_FALSE(b.release().clicked);
    }

    TEST_CASE("the button behavior is restored after a repeat button") {
        frames f;
        f.run(no_input, [](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) { (void)nkx::button(ctx, {.repeat = true}, "+"); }
        });
        CHECK(f.ctx.button_behavior == NK_BUTTON_DEFAULT);
    }

    TEST_CASE("a disabled button doesn't fire") {
        auto b = make([](nkx::context_ref ctx) {
            nkx::button_result r;
            nkx_disabled(ctx) { r = nkx::button(ctx, "OK"); }
            return r;
        });
        CHECK_FALSE(b.press().clicked);
        CHECK_FALSE(b.release().clicked);
    }

    // =========================================================================
    // Hover state
    // =========================================================================

    TEST_CASE("hover state: entered, hovered, left") {
        auto b = make([](nkx::context_ref ctx) { return nkx::button(ctx, "OK"); });
        const auto first = b.hover();
        const auto second = b.hover();
        const auto away = b.move_away();
        CHECK(first.hovered);
        CHECK(first.entered);
        CHECK_FALSE(first.exited);
        CHECK(second.hovered);
        CHECK_FALSE(second.entered);
        CHECK_FALSE(second.exited); // Nuklear's own LEFT flag is set here
        CHECK_FALSE(away.hovered);
        CHECK(away.exited);
        CHECK_FALSE(b.move_away().exited); // only on the frame it happens
    }

    TEST_CASE("a disabled button reports no hover state") {
        auto b = make([](nkx::context_ref ctx) {
            nkx::button_result r;
            nkx_disabled(ctx) { r = nkx::button(ctx, "OK"); }
            return r;
        });
        const auto over = b.hover();
        const auto away = b.move_away();
        CHECK_FALSE(over.hovered);
        CHECK_FALSE(over.entered);
        CHECK_FALSE(away.exited);
    }

    TEST_CASE("a clipped button reports nothing, not the previous widget's state") {
        frames f;
        nkx::button_result visible;
        nkx::button_result clipped;
        auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) { visible = nkx::button(ctx, "visible"); }
            nkx_row(ctx, 700, 1) { (void)nkx::next_widget_bounds(ctx); nkx::spacing(ctx); }
            nkx_row(ctx, 30, 1) { clipped = nkx::button(ctx, "below the window"); }
        };
        f.run(no_input, body);
        f.run([](nk_context* c) { nk_input_motion(c, 100, 20); }, body);
        CHECK(visible.hovered);
        CHECK_FALSE(clipped.hovered);
        CHECK_FALSE(clipped.clicked);
    }

    // =========================================================================
    // Drawing
    // =========================================================================

    TEST_CASE("text arguments are joined") {
        frames f;
        f.run(no_input, [](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) { (void)nkx::button(ctx, "Delete ", 3, " items"); }
        });
        REQUIRE(f.texts.size() == 1);
        CHECK(f.texts[0].text == "Delete 3 items");
    }

    TEST_CASE("a symbol goes on the side where it is written") {
        // Nuklear draws the plus symbol as a "+" glyph, so its position is visible in the text commands
        frames left;
        left.run(no_input, [](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) { (void)nkx::button(ctx, nkx::symbol::plus, "Add"); }
        });
        frames right;
        right.run(no_input, [](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) { (void)nkx::button(ctx, "Add", nkx::symbol::plus); }
        });
        CHECK(text_x(left.texts, "+") < text_x(left.texts, "Add"));
        CHECK(text_x(right.texts, "+") > text_x(right.texts, "Add"));
    }

    TEST_CASE("align moves the text of a text button, then the style is restored") {
        frames f;
        const nk_flags style_alignment = f.ctx.style.button.text_alignment;
        f.run(no_input, [](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) { (void)nkx::button(ctx, "centered"); }
            nkx_row(ctx, 30, 1) { (void)nkx::button(ctx, {.align = nkx::align::left}, "left"); }
        });
        CHECK(text_x(f.texts, "left") < text_x(f.texts, "centered"));
        CHECK(f.ctx.style.button.text_alignment == style_alignment);
    }

    TEST_CASE("color_button fills with the color, from any color type") {
        frames f;
        nkx::button_result result;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 30, 1) { result = nkx::color_button(ctx, my_color{12, 34, 56, 255}); }
        });
        bool found = false;
        for (const auto& c : f.fills) {
            found = found || same_color(c, nk_rgba(12, 34, 56, 255));
        }
        CHECK(found);
        CHECK_FALSE(result.clicked);
    }
}
