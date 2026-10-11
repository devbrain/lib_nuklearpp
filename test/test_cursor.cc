/**
 * @file test_cursor.cc
 * @brief Unit tests for nkx::load_cursor, nkx::wanted_cursor and nkx::set_cursor_visible
 */

#include <doctest/doctest.h>
#include <nuklearpp/cursor.hh>
#include <nuklearpp/edit.hh>
#include <nuklearpp/layout.hh>

#include "widget_frames.hh"

#include <array>
#include <string>

namespace {
    /// One frame of a movable, titled window at (0, 0, 300, 200) with a text field; returns the wanted cursor
    template<typename Input>
    nkx::cursor frame(nk_context& ctx, Input&& input, std::string& text) {
        nk_input_begin(&ctx);
        input(&ctx);
        nk_input_end(&ctx);
        if (nk_begin(&ctx, "W", nk_rect(0, 0, 300, 200), NK_WINDOW_TITLE | NK_WINDOW_MOVABLE)) {
            nk_layout_row_dynamic(&ctx, 30, 1);
            nkx::edit(nkx::context_ref(&ctx), text);
        }
        nk_end(&ctx);
        const nkx::cursor wanted = nkx::wanted_cursor(nkx::context_ref(&ctx)); // after the UI, before nk_clear
        nk_clear(&ctx);
        return wanted;
    }

    constexpr auto away = [](nk_context* c) { nk_input_motion(c, 250, 150); }; // empty window area
    constexpr auto over_field = [](nk_context* c) { nk_input_motion(c, 100, 50); };
}

namespace {
    template<typename C>
    concept loads_temporary = requires(nkx::context_ref c) { nkx::load_cursor(c, nkx::cursor::arrow, C{}); };
    template<typename C>
    concept loads_lvalue = requires(nkx::context_ref c, const C& k) { nkx::load_cursor(c, nkx::cursor::arrow, k); };
}

TEST_SUITE("nuklearpp_cursor") {

    TEST_CASE("cursor mirrors nk_style_cursor") {
        static_assert(static_cast<int>(nkx::cursor::arrow) == NK_CURSOR_ARROW);
        static_assert(static_cast<int>(nkx::cursor::resize_top_right_down_left) == NK_CURSOR_RESIZE_TOP_RIGHT_DOWN_LEFT);
        static_assert(nkx::cursor_count == 7);
        CHECK(true);
    }

    TEST_CASE("wanted_cursor tells text and move apart once cursors are loaded") {
        nk_user_font font = test_support::make_font();
        nk_context ctx{};
        nk_init_default(&ctx, &font);
        std::string text;

        // Without loaded cursors every request reads as arrow
        CHECK(frame(ctx, over_field, text) == nkx::cursor::arrow);

        std::array<struct nk_cursor, nkx::cursor_count> images{};
        for (std::size_t i = 0; i < images.size(); ++i) {
            nkx::load_cursor(nkx::context_ref(&ctx), static_cast<nkx::cursor>(i), images[i]);
        }
        CHECK(frame(ctx, away, text) == nkx::cursor::arrow);
        CHECK(frame(ctx, over_field, text) == nkx::cursor::text); // Nuklear asks only over the focused field;
                                                                 // the wrapper asks over any field

        // Dragging the header: press on it, then move
        (void)frame(ctx, [](nk_context* c) { nk_input_motion(c, 150, 8); nk_input_button(c, NK_BUTTON_LEFT, 150, 8, nk_true); },
                    text);
        CHECK(frame(ctx, [](nk_context* c) { nk_input_motion(c, 160, 12); }, text) == nkx::cursor::move);
        nk_free(&ctx);
    }

    TEST_CASE("set_cursor_visible turns Nuklear's own cursor drawing on and off") {
        nk_user_font font = test_support::make_font();
        nk_context ctx{};
        nk_init_default(&ctx, &font);
        nkx::set_cursor_visible(nkx::context_ref(&ctx), true);
        CHECK(ctx.style.cursor_visible);
        nkx::set_cursor_visible(nkx::context_ref(&ctx), false);
        CHECK_FALSE(ctx.style.cursor_visible);
        nk_free(&ctx);
    }

    TEST_CASE("load_cursor takes no temporary: Nuklear keeps its address (§31.13)") {
        static_assert(!loads_temporary<nk_cursor>);
        static_assert(loads_lvalue<nk_cursor>);
    }
}
