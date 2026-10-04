/**
 * @file test_window.cc
 * @brief Unit tests for nuklearpp window types
 */

#include <doctest/doctest.h>
#include <nuklearpp/window.hh>

#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace {
    struct custom_rect { int x, y, width, height; };

    nk_user_font make_font() {
        nk_user_font font{};
        font.height = 12.0f;
        font.width = [](nk_handle, float, const char*, int len) -> float {
            return static_cast<float>(len) * 8.0f;
        };
        return font;
    }

    // Headless context with a fixed-width fake font; frames run input begin/end, the body, then nk_clear
    struct test_context {
        nk_user_font font = make_font();
        nk_context ctx{};

        test_context() { nk_init_default(&ctx, &font); }
        ~test_context() { nk_free(&ctx); }
        test_context(const test_context&) = delete;
        test_context& operator=(const test_context&) = delete;

        [[nodiscard]] nk::context_ref ref() noexcept { return nk::context_ref(&ctx); }

        template<typename F>
        void frame(F&& body) {
            nk_input_begin(&ctx);
            nk_input_end(&ctx);
            body(ref());
            nk_clear(&ctx);
        }
    };

    constexpr struct nk_rect k_bounds{10, 20, 300, 200};
}

TEST_SUITE("nuklearpp_window") {

    TEST_CASE("window_flags mirror nk_panel_flags") {
        using nk::window_flags;
        using nk::detail::to_nk;

        static_assert(std::is_same_v<std::underlying_type_t<window_flags>, nk_flags>);
        static_assert(nk::flags_enum<window_flags>);

        static_assert(to_nk(nk::flags<window_flags>(window_flags::border)) == NK_WINDOW_BORDER);
        static_assert(to_nk(nk::flags<window_flags>(window_flags::movable)) == NK_WINDOW_MOVABLE);
        static_assert(to_nk(nk::flags<window_flags>(window_flags::scalable)) == NK_WINDOW_SCALABLE);
        static_assert(to_nk(nk::flags<window_flags>(window_flags::closable)) == NK_WINDOW_CLOSABLE);
        static_assert(to_nk(nk::flags<window_flags>(window_flags::minimizable)) == NK_WINDOW_MINIMIZABLE);
        static_assert(to_nk(nk::flags<window_flags>(window_flags::no_scrollbar)) == NK_WINDOW_NO_SCROLLBAR);
        static_assert(to_nk(nk::flags<window_flags>(window_flags::title)) == NK_WINDOW_TITLE);
        static_assert(to_nk(nk::flags<window_flags>(window_flags::scroll_auto_hide)) == NK_WINDOW_SCROLL_AUTO_HIDE);
        static_assert(to_nk(nk::flags<window_flags>(window_flags::background)) == NK_WINDOW_BACKGROUND);
        static_assert(to_nk(nk::flags<window_flags>(window_flags::scale_left)) == NK_WINDOW_SCALE_LEFT);
        static_assert(to_nk(nk::flags<window_flags>(window_flags::no_input)) == NK_WINDOW_NO_INPUT);
        CHECK(true);
    }

    TEST_CASE("window_flags combine into a typical window style") {
        using nk::window_flags;

        constexpr auto style = window_flags::border | window_flags::movable | window_flags::scalable |
                               window_flags::minimizable | window_flags::title;
        static_assert(std::is_same_v<std::remove_const_t<decltype(style)>, nk::flags<window_flags>>);
        static_assert(nk::detail::to_nk(style) ==
                      (NK_WINDOW_BORDER | NK_WINDOW_MOVABLE | NK_WINDOW_SCALABLE | NK_WINDOW_MINIMIZABLE | NK_WINDOW_TITLE));
        static_assert(style.has(window_flags::title));
        static_assert(!style.any(window_flags::closable | window_flags::no_input));
        CHECK(true);
    }

    TEST_CASE("public flags don't overlap Nuklear's internal window state bits") {
        constexpr nk_flags internal = NK_WINDOW_PRIVATE | NK_WINDOW_ROM | NK_WINDOW_HIDDEN | NK_WINDOW_CLOSED |
                                      NK_WINDOW_MINIMIZED | NK_WINDOW_REMOVE_ROM;
        using nk::window_flags;
        constexpr auto all = window_flags::border | window_flags::movable | window_flags::scalable |
                             window_flags::closable | window_flags::minimizable | window_flags::no_scrollbar |
                             window_flags::title | window_flags::scroll_auto_hide | window_flags::background |
                             window_flags::scale_left | window_flags::no_input;
        static_assert((nk::detail::to_nk(all) & internal) == 0);
        CHECK(true);
    }

    // =========================================================================
    // window scope
    // =========================================================================

    TEST_CASE("window: compile-time properties") {
        using nk::window;
        using nk::window_flags;

        static_assert(!std::is_copy_constructible_v<window>);
        static_assert(!std::is_move_constructible_v<window>);
        static_assert(!std::is_convertible_v<window, bool>);

        // Only a named window can be tested: `if (nk::window(...))` would call nk_end before the body
        static_assert(std::is_constructible_v<bool, window&>);
        static_assert(!std::is_constructible_v<bool, window>);
        static_assert(!std::is_constructible_v<bool, window&&>);

        // Title / name accept any text type, bounds any rect type, flags a single flag, a combination or nothing
        static_assert(std::is_constructible_v<window, nk::context_ref, const char (&)[5], struct nk_rect>);
        static_assert(std::is_constructible_v<window, nk::context_ref, std::string, custom_rect, window_flags>);
        static_assert(std::is_constructible_v<window, nk::context_ref, std::string_view, struct nk_rect,
                                              nk::flags<window_flags>>);
        static_assert(std::is_constructible_v<window, nk::context_ref, std::vector<char>, struct nk_rect>);
        static_assert(std::is_constructible_v<window, nk::context_ref, const char*, std::string, custom_rect,
                                              nk::flags<window_flags>>);

        // Rejected: non-text titles, non-rect bounds, raw integer flags
        static_assert(!std::is_constructible_v<window, nk::context_ref, int, struct nk_rect>);
        static_assert(!std::is_constructible_v<window, nk::context_ref, const char*, struct nk_vec2>);
        static_assert(!std::is_constructible_v<window, nk::context_ref, const char*, struct nk_rect, nk_flags>);
        CHECK(true);
    }

    TEST_CASE("window: opens, applies bounds and flags, and ends") {
        test_context t;
        t.frame([&](nk::context_ref ctx) {
            {
                nk::window win(ctx, "Demo", custom_rect{10, 20, 300, 200},
                               nk::window_flags::border | nk::window_flags::title);
                REQUIRE(static_cast<bool>(win));
                REQUIRE(t.ctx.current != nullptr);

                const auto bounds = nk_window_get_bounds(ctx);
                CHECK(bounds.x == doctest::Approx(10.0f));
                CHECK(bounds.y == doctest::Approx(20.0f));
                CHECK(bounds.w == doctest::Approx(300.0f));
                CHECK(bounds.h == doctest::Approx(200.0f));

                CHECK((t.ctx.current->flags & NK_WINDOW_BORDER) != 0);
                CHECK((t.ctx.current->flags & NK_WINDOW_TITLE) != 0);
                CHECK((t.ctx.current->flags & NK_WINDOW_MOVABLE) == 0);
            }
            CHECK(t.ctx.current == nullptr);
            CHECK(nk_window_find(ctx, "Demo") != nullptr);
        });
    }

    TEST_CASE("window: single flag and no flags") {
        test_context t;
        t.frame([&](nk::context_ref ctx) {
            {
                nk::window win(ctx, "Single", k_bounds, nk::window_flags::movable);
                REQUIRE(static_cast<bool>(win));
                CHECK((t.ctx.current->flags & NK_WINDOW_MOVABLE) != 0);
            }
            {
                nk::window win(ctx, "Plain", k_bounds);
                REQUIRE(static_cast<bool>(win));
                CHECK((t.ctx.current->flags & (NK_WINDOW_BORDER | NK_WINDOW_TITLE | NK_WINDOW_MOVABLE)) == 0);
            }
        });
    }

    TEST_CASE("window: title types") {
        test_context t;
        t.frame([&](nk::context_ref ctx) {
            const std::string str = "FromString";
            { nk::window win(ctx, str, k_bounds); }
            CHECK(nk_window_find(ctx, "FromString") != nullptr);

            // Non-null-terminated slice: only "Slice" must be used as the name
            const std::string_view sv = std::string_view("SliceTRAILING").substr(0, 5);
            { nk::window win(ctx, sv, k_bounds); }
            CHECK(nk_window_find(ctx, "Slice") != nullptr);
            CHECK(nk_window_find(ctx, "SliceTRAILING") == nullptr);

            const std::vector<char> vec{'V', 'e', 'c'};
            { nk::window win(ctx, vec, k_bounds); }
            CHECK(nk_window_find(ctx, "Vec") != nullptr);

            // Longer than NK_WINDOW_MAX_NAME: identity still uses the full name
            const std::string long_name(2 * NK_WINDOW_MAX_NAME, 'n');
            { nk::window win(ctx, long_name, k_bounds); }
            CHECK(nk_window_find(ctx, long_name.c_str()) != nullptr);
        });
    }

    TEST_CASE("window: titled overload keeps identity while the title changes") {
        test_context t;
        nk_window* first = nullptr;

        t.frame([&](nk::context_ref ctx) {
            nk::window win(ctx, "stats", "FPS: 60", k_bounds, nk::window_flags::title);
            REQUIRE(static_cast<bool>(win));
            first = t.ctx.current;
        });
        t.frame([&](nk::context_ref ctx) {
            nk::window win(ctx, "stats", std::string("FPS: 59"), k_bounds, nk::window_flags::title);
            REQUIRE(static_cast<bool>(win));
            CHECK(t.ctx.current == first);
        });
        CHECK(nk_window_find(&t.ctx, "stats") == first);
        CHECK(nk_window_find(&t.ctx, "FPS: 60") == nullptr);
    }

    TEST_CASE("window: persists across frames") {
        test_context t;
        nk_window* first = nullptr;
        for (int i = 0; i < 3; ++i) {
            t.frame([&](nk::context_ref ctx) {
                nk::window win(ctx, "Persistent", k_bounds);
                if (i == 0) {
                    first = t.ctx.current;
                }
                CHECK(t.ctx.current == first);
            });
        }
    }

    TEST_CASE("window: minimized returns false but still ends") {
        test_context t;
        const auto wflags = nk::window_flags::title | nk::window_flags::minimizable;

        t.frame([&](nk::context_ref ctx) { nk::window win(ctx, "Mini", k_bounds, wflags); });
        nk_window_collapse(&t.ctx, "Mini", NK_MINIMIZED);

        t.frame([&](nk::context_ref ctx) {
            {
                nk::window win(ctx, "Mini", k_bounds, wflags);
                CHECK_FALSE(static_cast<bool>(win));
            }
            CHECK(t.ctx.current == nullptr);
            // A following window must open normally, proving the stack is balanced
            nk::window next(ctx, "Next", k_bounds);
            CHECK(static_cast<bool>(next));
        });
    }

    TEST_CASE("window: draws widgets inside the scope") {
        test_context t;
        t.frame([&](nk::context_ref ctx) {
            if (nk::window win(ctx, "Widgets", k_bounds, nk::window_flags::border); win) {
                nk_layout_row_dynamic(ctx, 25, 1);
                nk_label(ctx, "hello", NK_TEXT_LEFT);
            }
            int texts = 0;
            const struct nk_command* cmd = nullptr;
            nk_foreach(cmd, &t.ctx) {
                if (cmd->type == NK_COMMAND_TEXT) {
                    ++texts;
                }
            }
            CHECK(texts == 1);
        });
    }
}
