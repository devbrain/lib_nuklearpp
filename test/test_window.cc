/**
 * @file test_window.cc
 * @brief Unit tests for nuklearpp window types
 */

#include <doctest/doctest.h>
#include <nuklearpp/input.hh>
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

        [[nodiscard]] nkx::context_ref ref() noexcept { return nkx::context_ref(&ctx); }

        template<typename F>
        void frame(F&& body) {
            frame([](nk_context*) {}, body);
        }

        template<typename Input, typename F>
        void frame(Input&& input, F&& body) {
            nk_input_begin(&ctx);
            input(&ctx);
            nk_input_end(&ctx);
            body(ref());
            nk_clear(&ctx);
        }
    };

    constexpr struct nk_rect k_bounds{10, 20, 300, 200};

    // The close button of a titled window at k_bounds: the header is 28 px (font 12 + padding 4 + label padding 4,
    // twice), the button 20 px square, 4 px in from the right
    constexpr int k_close_x = 296;
    constexpr int k_close_y = 34;

    auto press_at(int x, int y) {
        return [=](nk_context* c) { nk_input_motion(c, x, y); nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true); };
    }

    auto release_at(int x, int y) {
        return [=](nk_context* c) { nk_input_motion(c, x, y); nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); };
    }

    constexpr auto k_closable = nkx::window_flags::title | nkx::window_flags::closable | nkx::window_flags::movable;
}

TEST_SUITE("nuklearpp_window") {

    TEST_CASE("window_flags mirror nk_panel_flags") {
        using nkx::window_flags;
        using nkx::detail::to_nk;

        static_assert(std::is_same_v<std::underlying_type_t<window_flags>, nk_flags>);
        static_assert(nkx::flags_enum<window_flags>);

        static_assert(to_nk(nkx::flags<window_flags>(window_flags::border)) == NK_WINDOW_BORDER);
        static_assert(to_nk(nkx::flags<window_flags>(window_flags::movable)) == NK_WINDOW_MOVABLE);
        static_assert(to_nk(nkx::flags<window_flags>(window_flags::scalable)) == NK_WINDOW_SCALABLE);
        static_assert(to_nk(nkx::flags<window_flags>(window_flags::closable)) == NK_WINDOW_CLOSABLE);
        static_assert(to_nk(nkx::flags<window_flags>(window_flags::minimizable)) == NK_WINDOW_MINIMIZABLE);
        static_assert(to_nk(nkx::flags<window_flags>(window_flags::no_scrollbar)) == NK_WINDOW_NO_SCROLLBAR);
        static_assert(to_nk(nkx::flags<window_flags>(window_flags::title)) == NK_WINDOW_TITLE);
        static_assert(to_nk(nkx::flags<window_flags>(window_flags::scroll_auto_hide)) == NK_WINDOW_SCROLL_AUTO_HIDE);
        static_assert(to_nk(nkx::flags<window_flags>(window_flags::background)) == NK_WINDOW_BACKGROUND);
        static_assert(to_nk(nkx::flags<window_flags>(window_flags::scale_left)) == NK_WINDOW_SCALE_LEFT);
        static_assert(to_nk(nkx::flags<window_flags>(window_flags::no_input)) == NK_WINDOW_NO_INPUT);
        CHECK(true);
    }

    TEST_CASE("window_flags combine into a typical window style") {
        using nkx::window_flags;

        constexpr auto style = window_flags::border | window_flags::movable | window_flags::scalable |
                               window_flags::minimizable | window_flags::title;
        static_assert(std::is_same_v<std::remove_const_t<decltype(style)>, nkx::flags<window_flags>>);
        static_assert(nkx::detail::to_nk(style) ==
                      (NK_WINDOW_BORDER | NK_WINDOW_MOVABLE | NK_WINDOW_SCALABLE | NK_WINDOW_MINIMIZABLE | NK_WINDOW_TITLE));
        static_assert(style.has(window_flags::title));
        static_assert(!style.any(window_flags::closable | window_flags::no_input));
        CHECK(true);
    }

    TEST_CASE("public flags don't overlap Nuklear's internal window state bits") {
        constexpr nk_flags internal = NK_WINDOW_PRIVATE | NK_WINDOW_ROM | NK_WINDOW_HIDDEN | NK_WINDOW_CLOSED |
                                      NK_WINDOW_MINIMIZED | NK_WINDOW_REMOVE_ROM;
        using nkx::window_flags;
        constexpr auto all = window_flags::border | window_flags::movable | window_flags::scalable |
                             window_flags::closable | window_flags::minimizable | window_flags::no_scrollbar |
                             window_flags::title | window_flags::scroll_auto_hide | window_flags::background |
                             window_flags::scale_left | window_flags::no_input;
        static_assert((nkx::detail::to_nk(all) & internal) == 0);
        CHECK(true);
    }

    // =========================================================================
    // window scope
    // =========================================================================

    TEST_CASE("window: compile-time properties") {
        using nkx::window;
        using nkx::window_flags;

        static_assert(!std::is_copy_constructible_v<window>);
        static_assert(!std::is_move_constructible_v<window>);
        static_assert(!std::is_convertible_v<window, bool>);

        // Only a named window can be tested: `if (nkx::window(...))` would call nk_end before the body
        static_assert(std::is_constructible_v<bool, window&>);
        static_assert(!std::is_constructible_v<bool, window>);
        static_assert(!std::is_constructible_v<bool, window&&>);

        // Title / name accept any text type, bounds any rect type, flags a single flag, a combination or nothing
        static_assert(std::is_constructible_v<window, nkx::context_ref, const char (&)[5], struct nk_rect>);
        static_assert(std::is_constructible_v<window, nkx::context_ref, std::string, custom_rect, window_flags>);
        static_assert(std::is_constructible_v<window, nkx::context_ref, std::string_view, struct nk_rect,
                                              nkx::flags<window_flags>>);
        static_assert(std::is_constructible_v<window, nkx::context_ref, std::vector<char>, struct nk_rect>);
        static_assert(std::is_constructible_v<window, nkx::context_ref, const char*, std::string, custom_rect,
                                              nkx::flags<window_flags>>);

        // Rejected: non-text titles, non-rect bounds, raw integer flags
        static_assert(!std::is_constructible_v<window, nkx::context_ref, int, struct nk_rect>);
        static_assert(!std::is_constructible_v<window, nkx::context_ref, const char*, struct nk_vec2>);
        static_assert(!std::is_constructible_v<window, nkx::context_ref, const char*, struct nk_rect, nk_flags>);
        CHECK(true);
    }

    TEST_CASE("window: opens, applies bounds and flags, and ends") {
        test_context t;
        t.frame([&](nkx::context_ref ctx) {
            {
                nkx::window win(ctx, "Demo", custom_rect{10, 20, 300, 200},
                               nkx::window_flags::border | nkx::window_flags::title);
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
        t.frame([&](nkx::context_ref ctx) {
            {
                nkx::window win(ctx, "Single", k_bounds, nkx::window_flags::movable);
                REQUIRE(static_cast<bool>(win));
                CHECK((t.ctx.current->flags & NK_WINDOW_MOVABLE) != 0);
            }
            {
                nkx::window win(ctx, "Plain", k_bounds);
                REQUIRE(static_cast<bool>(win));
                CHECK((t.ctx.current->flags & (NK_WINDOW_BORDER | NK_WINDOW_TITLE | NK_WINDOW_MOVABLE)) == 0);
            }
        });
    }

    TEST_CASE("window: title types") {
        test_context t;
        t.frame([&](nkx::context_ref ctx) {
            const std::string str = "FromString";
            { nkx::window win(ctx, str, k_bounds); }
            CHECK(nk_window_find(ctx, "FromString") != nullptr);

            // Non-null-terminated slice: only "Slice" must be used as the name
            const std::string_view sv = std::string_view("SliceTRAILING").substr(0, 5);
            { nkx::window win(ctx, sv, k_bounds); }
            CHECK(nk_window_find(ctx, "Slice") != nullptr);
            CHECK(nk_window_find(ctx, "SliceTRAILING") == nullptr);

            const std::vector<char> vec{'V', 'e', 'c'};
            { nkx::window win(ctx, vec, k_bounds); }
            CHECK(nk_window_find(ctx, "Vec") != nullptr);

            // Longer than NK_WINDOW_MAX_NAME: identity still uses the full name
            const std::string long_name(2 * NK_WINDOW_MAX_NAME, 'n');
            { nkx::window win(ctx, long_name, k_bounds); }
            CHECK(nk_window_find(ctx, long_name.c_str()) != nullptr);
        });
    }

    TEST_CASE("window: titled overload keeps identity while the title changes") {
        test_context t;
        nk_window* first = nullptr;

        t.frame([&](nkx::context_ref ctx) {
            nkx::window win(ctx, "stats", "FPS: 60", k_bounds, nkx::window_flags::title);
            REQUIRE(static_cast<bool>(win));
            first = t.ctx.current;
        });
        t.frame([&](nkx::context_ref ctx) {
            nkx::window win(ctx, "stats", std::string("FPS: 59"), k_bounds, nkx::window_flags::title);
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
            t.frame([&](nkx::context_ref ctx) {
                nkx::window win(ctx, "Persistent", k_bounds);
                if (i == 0) {
                    first = t.ctx.current;
                }
                CHECK(t.ctx.current == first);
            });
        }
    }

    TEST_CASE("window: minimized returns false but still ends") {
        test_context t;
        const auto wflags = nkx::window_flags::title | nkx::window_flags::minimizable;

        t.frame([&](nkx::context_ref ctx) { nkx::window win(ctx, "Mini", k_bounds, wflags); });
        nk_window_collapse(&t.ctx, "Mini", NK_MINIMIZED);

        t.frame([&](nkx::context_ref ctx) {
            {
                nkx::window win(ctx, "Mini", k_bounds, wflags);
                CHECK_FALSE(static_cast<bool>(win));
            }
            CHECK(t.ctx.current == nullptr);
            // A following window must open normally, proving the stack is balanced
            nkx::window next(ctx, "Next", k_bounds);
            CHECK(static_cast<bool>(next));
        });
    }

    TEST_CASE("window: draws widgets inside the scope") {
        test_context t;
        t.frame([&](nkx::context_ref ctx) {
            if (nkx::window win(ctx, "Widgets", k_bounds, nkx::window_flags::border); win) {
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

    // =========================================================================
    // Open state, queries, operations by name
    // =========================================================================

    TEST_CASE("window: the open overloads take a bool lvalue") {
        using nkx::window;
        static_assert(std::is_constructible_v<window, nkx::context_ref, bool&, const char*, struct nk_rect,
                                              nkx::flags<nkx::window_flags>>);
        static_assert(std::is_constructible_v<window, nkx::context_ref, bool&, std::string, std::string_view,
                                              custom_rect>);
        static_assert(!std::is_constructible_v<window, nkx::context_ref, bool, const char*, struct nk_rect>);
        CHECK(true);
    }

    TEST_CASE("window: the close button clears `open`; the window stays hidden with its state, and reopens on top") {
        test_context t;
        bool open = true;
        bool shown = false;
        const auto draw = [&](nkx::context_ref ctx) {
            nkx::window win(ctx, open, "Tool", k_bounds, k_closable);
            shown = static_cast<bool>(win);
        };
        const auto other = [&](nkx::context_ref ctx) {
            nkx::window win(ctx, "Other", nk_rect(400, 20, 100, 100), nkx::window_flags::border);
        };
        const auto both = [&](nkx::context_ref ctx) { draw(ctx); other(ctx); };

        t.frame(both);
        CHECK(shown);
        REQUIRE(nkx::set_window_position(t.ref(), "Tool", nk_vec2(50, 60))); // a state to keep across the close
        t.frame(both);

        // Clicks follow the button trigger: one of the two frames fires the close button
        t.frame(press_at(k_close_x + 40, k_close_y + 40), both);
        t.frame(release_at(k_close_x + 40, k_close_y + 40), both);
        CHECK_FALSE(open);
        t.frame(both);
        CHECK_FALSE(shown);
        const auto closed = nkx::find_window(t.ref(), "Tool");
        REQUIRE(closed.has_value());
        CHECK(closed->hidden);
        CHECK_FALSE(closed->focused);

        // Several frames later the window still exists (it is begun, hidden, every frame)
        for (int i = 0; i < 3; ++i) {
            t.frame(both);
        }
        REQUIRE(nkx::find_window(t.ref(), "Tool").has_value());

        nkx::focus_window(t.ref(), "Other");
        open = true;
        t.frame(both);
        CHECK(shown);
        const auto reopened = nkx::find_window(t.ref(), "Tool");
        REQUIRE(reopened.has_value());
        CHECK_FALSE(reopened->hidden);
        CHECK(reopened->focused); // brought to the front
        CHECK(reopened->bounds.x == doctest::Approx(50.0f)); // kept its position
        CHECK(reopened->bounds.y == doctest::Approx(60.0f));
    }

    TEST_CASE("window: a closed window that had the focus survives windows added later, and others get the focus") {
        test_context t;
        bool open = true;
        bool late = false;
        bool other_shown = false;
        const auto draw = [&](nkx::context_ref ctx) {
            { nkx::window other(ctx, "Other", nk_rect(400, 20, 100, 100), nkx::window_flags::border); }
            { nkx::window tool(ctx, open, "Tool", k_bounds, k_closable); }
            if (late) {
                nkx::window extra(ctx, "Late", nk_rect(600, 20, 100, 100), nkx::window_flags::border);
            }
            other_shown = true;
        };
        t.frame(draw);
        REQUIRE(nkx::set_window_position(t.ref(), "Tool", nk_vec2(70, 80)));
        t.frame(press_at(k_close_x + 60, k_close_y + 60), draw); // moved by (60, 60); the press focuses Tool
        t.frame(release_at(k_close_x + 60, k_close_y + 60), draw);
        REQUIRE_FALSE(open);
        CHECK(nkx::find_window(t.ref(), "Other")->focused); // the focus moved on

        late = true;
        t.frame(draw);
        t.frame(draw);
        const auto tool = nkx::find_window(t.ref(), "Tool");
        REQUIRE(tool.has_value());
        CHECK(tool->hidden);
        open = true;
        t.frame(draw);
        CHECK(nkx::find_window(t.ref(), "Tool")->bounds.x == doctest::Approx(70.0f)); // the same window, state kept
        CHECK(nkx::find_window(t.ref(), "Tool")->focused);
        CHECK(other_shown);
    }

    TEST_CASE("window: `open` false from the start: begun hidden, nothing drawn") {
        test_context t;
        bool open = false;
        t.frame([&](nkx::context_ref ctx) {
            {
                nkx::window win(ctx, open, "Hidden", k_bounds, k_closable);
                CHECK_FALSE(static_cast<bool>(win));
            }
            const struct nk_command* cmd = nullptr;
            int commands = 0;
            nk_foreach(cmd, &t.ctx) { ++commands; }
            CHECK(commands == 0);
        });
        CHECK_FALSE(open);
        const auto info = nkx::find_window(t.ref(), "Hidden");
        REQUIRE(info.has_value());
        CHECK(info->hidden);
    }

    TEST_CASE("window: an open window that isn't closed stays open") {
        test_context t;
        bool open = true;
        for (int i = 0; i < 3; ++i) {
            t.frame([&](nkx::context_ref ctx) {
                nkx::window win(ctx, open, "Stay", k_bounds, k_closable);
                CHECK(static_cast<bool>(win));
            });
        }
        CHECK(open);
    }

    TEST_CASE("find_window: nullopt for a window never begun, or not begun last frame") {
        test_context t;
        CHECK_FALSE(nkx::find_window(t.ref(), "Nope").has_value());
        t.frame([&](nkx::context_ref ctx) { nkx::window win(ctx, "Once", k_bounds); });
        const auto info = nkx::find_window(t.ref(), std::string("Once"));
        REQUIRE(info.has_value());
        CHECK_FALSE(info->hidden);
        CHECK_FALSE(info->collapsed);
        CHECK(info->focused);
        CHECK(info->bounds.w == doctest::Approx(300.0f));
        t.frame([](nkx::context_ref) {});
        CHECK_FALSE(nkx::find_window(t.ref(), "Once").has_value());
    }

    TEST_CASE("operations by name report a missing window instead of doing nothing silently") {
        test_context t;
        CHECK_FALSE(nkx::set_window_bounds(t.ref(), "Nope", k_bounds));
        CHECK_FALSE(nkx::set_window_position(t.ref(), "Nope", nk_vec2(1, 2)));
        CHECK_FALSE(nkx::set_window_size(t.ref(), "Nope", nk_vec2(1, 2)));
        CHECK_FALSE(nkx::focus_window(t.ref(), "Nope"));
        CHECK_FALSE(nkx::set_window_collapsed(t.ref(), "Nope", true));
    }

    TEST_CASE("set_window_bounds / size move a movable window; set_window_collapsed collapses and expands it") {
        test_context t;
        bool shown = false;
        const auto draw = [&](nkx::context_ref ctx) {
            nkx::window win(ctx, "Moving", k_bounds, nkx::window_flags::title | nkx::window_flags::movable);
            shown = static_cast<bool>(win);
        };
        t.frame(draw);
        CHECK(nkx::set_window_bounds(t.ref(), "Moving", nk_rect(100, 110, 200, 150)));
        t.frame(draw);
        CHECK(nkx::find_window(t.ref(), "Moving")->bounds.x == doctest::Approx(100.0f));
        CHECK(nkx::set_window_size(t.ref(), "Moving", nk_vec2(220, 160)));
        t.frame(draw);
        const auto moved = nkx::find_window(t.ref(), "Moving");
        CHECK(moved->bounds.x == doctest::Approx(100.0f));
        CHECK(moved->bounds.w == doctest::Approx(220.0f));
        CHECK(moved->bounds.h == doctest::Approx(160.0f));

        CHECK(nkx::set_window_collapsed(t.ref(), "Moving", true));
        t.frame(draw);
        CHECK_FALSE(shown);
        CHECK(nkx::find_window(t.ref(), "Moving")->collapsed);
        CHECK(nkx::set_window_collapsed(t.ref(), "Moving", false));
        t.frame(draw);
        CHECK(shown);
    }

    TEST_CASE("focus_window brings a window to the front") {
        test_context t;
        const auto draw = [&](nkx::context_ref ctx) {
            { nkx::window a(ctx, "A", k_bounds, nkx::window_flags::border); }
            { nkx::window b(ctx, "B", nk_rect(400, 20, 100, 100), nkx::window_flags::border); }
        };
        t.frame(draw);
        t.frame(draw);
        const bool a_first = nkx::find_window(t.ref(), "A")->focused;
        const char* other = a_first ? "B" : "A";
        CHECK(nkx::focus_window(t.ref(), other));
        t.frame(draw);
        CHECK(nkx::find_window(t.ref(), other)->focused);
        CHECK_FALSE(nkx::find_window(t.ref(), a_first ? "A" : "B")->focused);
    }

    TEST_CASE("window queries: bounds, content region, focus, hover, scroll") {
        test_context t;
        const auto draw = [&](nkx::context_ref ctx, auto check) {
            if (auto win = nkx::window(ctx, "Q", k_bounds, nkx::window_flags::title)) {
                nk_layout_row_dynamic(ctx, 30, 1);
                for (int i = 0; i < 20; ++i) {
                    nk_label(ctx, "row", NK_TEXT_LEFT);
                }
                check(win);
            }
        };
        t.frame(press_at(50, 100), [&](nkx::context_ref ctx) {
            draw(ctx, [&](const nkx::window& win) {
                CHECK(win.bounds().x == doctest::Approx(10.0f));
                CHECK(win.bounds().w == doctest::Approx(300.0f));
                const struct nk_rect content = win.content_region();
                CHECK(content.y > 20.0f + 27.0f); // below the header
                CHECK(content.h < 200.0f);
                CHECK(win.focused());
                CHECK(win.hovered());
                CHECK(win.scroll().y == 0);
                win.set_scroll(nk_scroll{0, 40});
            });
        });
        t.frame([&](nkx::context_ref ctx) {
            draw(ctx, [&](const nkx::window& win) {
                const nk_scroll offset = win.scroll(); // the same type as for groups and popups
                CHECK(offset.y == 40);
                win.set_scroll(nk_scroll{0, 0});
                CHECK(win.scroll().y == 0);
            });
        });
    }

    TEST_CASE("wants_mouse: over a window, or while a widget is held") {
        test_context t;
        const auto draw = [&](nkx::context_ref ctx) {
            if (auto win = nkx::window(ctx, "M", k_bounds, nkx::window_flags::border)) {
                nk_layout_row_dynamic(ctx, 30, 1);
                static float value = 0.5f;
                nk_slider_float(ctx, 0.0f, &value, 1.0f, 0.1f);
            }
        };
        t.frame([](nk_context* c) { nk_input_motion(c, 600, 500); }, draw);
        CHECK_FALSE(nkx::wants_mouse(t.ref()));
        t.frame([](nk_context* c) { nk_input_motion(c, 50, 100); }, draw);
        CHECK(nkx::wants_mouse(t.ref()));
    }
}
