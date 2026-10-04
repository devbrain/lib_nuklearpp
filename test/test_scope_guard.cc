/**
 * @file test_scope_guard.cc
 * @brief Unit tests for nkx::detail::scope_guard
 */

#include <doctest/doctest.h>
#include <nuklearpp/detail/scope_guard.hh>

#include <stdexcept>
#include <type_traits>
#include <vector>

namespace {
    using nkx::detail::end_rule;
    using nkx::detail::scope_guard;

    // Records every end call as (which ender, which context), in call order
    struct end_call {
        int id;
        nk_context* ctx;
    };

    std::vector<end_call> g_calls;

    void end_a(nk_context* ctx) { g_calls.push_back({1, ctx}); }
    void end_b(nk_context* ctx) { g_calls.push_back({2, ctx}); }
    nk_bool end_returning_bool(nk_context* ctx) {
        g_calls.push_back({3, ctx});
        return nk_true;
    }

    struct always_guard : scope_guard<end_rule::always, end_a> {
        always_guard(nkx::context_ref ctx, bool status) : scope_guard(ctx, status) {}
    };

    struct if_open_guard : scope_guard<end_rule::if_open, end_a> {
        if_open_guard(nkx::context_ref ctx, bool status) : scope_guard(ctx, status) {}
    };

    struct other_guard : scope_guard<end_rule::always, end_b> {
        explicit other_guard(nkx::context_ref ctx) : scope_guard(ctx, true) {}
    };

    struct bool_ender_guard : scope_guard<end_rule::always, end_returning_bool> {
        explicit bool_ender_guard(nkx::context_ref ctx) : scope_guard(ctx, true) {}
    };

    always_guard make_guard(nkx::context_ref ctx) {
        return always_guard(ctx, true); // guaranteed copy elision: no copy/move needed
    }

    void throw_inside_scope(nkx::context_ref ctx) {
        always_guard guard(ctx, true);
        throw std::runtime_error("unwind");
    }

    // Real Nuklear scopes built on scope_guard
    struct window_scope : scope_guard<end_rule::always, nk_end> {
        window_scope(nkx::context_ref ctx, const char* title, nk_flags flags)
            : scope_guard(ctx, nk_begin(ctx, title, nk_rect(10, 10, 200, 200), flags) != 0) {}
    };

    struct group_scope : scope_guard<end_rule::if_open, nk_group_end> {
        group_scope(nkx::context_ref ctx, const char* title)
            : scope_guard(ctx, nk_group_begin(ctx, title, NK_WINDOW_BORDER) != 0) {}
    };

    struct style_float_scope : scope_guard<end_rule::if_open, nk_style_pop_float> {
        style_float_scope(nkx::context_ref ctx, float* address, float value)
            : scope_guard(ctx, nk_style_push_float(ctx, address, value) != 0) {}
    };

    template<auto Ender>
    concept valid_ender = requires { typename scope_guard<end_rule::always, Ender>; };

    template<typename T>
    concept testable_as_lvalue = requires(const T& t) { static_cast<bool>(t); };

    template<typename T>
    concept testable_as_rvalue = requires { static_cast<bool>(std::declval<T>()); };

    void takes_int(int) {}
    void takes_two(nk_context*, int) {}

    nk_user_font make_font() {
        nk_user_font font{};
        font.height = 12.0f;
        font.width = [](nk_handle, float, const char*, int len) -> float {
            return static_cast<float>(len) * 8.0f;
        };
        return font;
    }
}

TEST_SUITE("nuklearpp_scope_guard") {

    // =========================================================================
    // Compile-time properties
    // =========================================================================

    TEST_CASE("guards are neither copyable nor movable") {
        static_assert(!std::is_copy_constructible_v<always_guard>);
        static_assert(!std::is_copy_assignable_v<always_guard>);
        static_assert(!std::is_move_constructible_v<always_guard>);
        static_assert(!std::is_move_assignable_v<always_guard>);
        CHECK(true);
    }

    TEST_CASE("operator bool is explicit") {
        static_assert(!std::is_convertible_v<always_guard, bool>);
        static_assert(std::is_constructible_v<bool, always_guard&>);
        static_assert(noexcept(static_cast<bool>(std::declval<const always_guard&>())));
        CHECK(true);
    }

    TEST_CASE("operator bool is rejected on temporaries") {
        // `if (guard(...))` would end the scope before the body runs, so it must not compile
        static_assert(testable_as_lvalue<always_guard>);
        static_assert(testable_as_lvalue<if_open_guard>);
        static_assert(!testable_as_rvalue<always_guard>);
        static_assert(!testable_as_rvalue<if_open_guard>);
        static_assert(!std::is_constructible_v<bool, always_guard>);
        static_assert(!std::is_constructible_v<bool, always_guard&&>);
        CHECK(true);
    }

    TEST_CASE("the end function is part of the type, not stored") {
        static_assert(sizeof(always_guard) == sizeof(nkx::context_ref) * 2);
        static_assert(sizeof(always_guard) == sizeof(other_guard));
        static_assert(!std::is_same_v<always_guard::scope_guard, other_guard::scope_guard>);
        CHECK(true);
    }

    TEST_CASE("Ender must be callable with nk_context*") {
        static_assert(valid_ender<end_a>);
        static_assert(valid_ender<nk_end>);
        static_assert(valid_ender<end_returning_bool>); // return value is ignored
        static_assert(valid_ender<nk_style_pop_float>);

        static_assert(!valid_ender<nullptr>);
        static_assert(!valid_ender<42>);
        static_assert(!valid_ender<takes_int>);
        static_assert(!valid_ender<takes_two>);
        CHECK(true);
    }

    // =========================================================================
    // End rules
    // =========================================================================

    TEST_CASE("end_rule::always ends regardless of begin's result") {
        nk_context ctx{};

        g_calls.clear();
        {
            always_guard guard(nkx::context_ref{&ctx}, true);
            CHECK(static_cast<bool>(guard));
            CHECK(g_calls.empty());
        }
        REQUIRE(g_calls.size() == 1);
        CHECK(g_calls[0].id == 1);
        CHECK(g_calls[0].ctx == &ctx);

        g_calls.clear();
        {
            always_guard guard(nkx::context_ref{&ctx}, false);
            CHECK_FALSE(static_cast<bool>(guard));
        }
        CHECK(g_calls.size() == 1);
    }

    TEST_CASE("end_rule::if_open ends only when begin succeeded") {
        nk_context ctx{};

        g_calls.clear();
        {
            if_open_guard guard(nkx::context_ref{&ctx}, true);
            CHECK(static_cast<bool>(guard));
        }
        CHECK(g_calls.size() == 1);

        g_calls.clear();
        {
            if_open_guard guard(nkx::context_ref{&ctx}, false);
            CHECK_FALSE(static_cast<bool>(guard));
        }
        CHECK(g_calls.empty());
    }

    TEST_CASE("usable directly in an if condition") {
        nk_context ctx{};

        g_calls.clear();
        bool body_ran = false;
        if (if_open_guard guard(nkx::context_ref{&ctx}, true); guard) {
            body_ran = true;
            CHECK(g_calls.empty()); // still open inside the body
        }
        CHECK(body_ran);
        CHECK(g_calls.size() == 1);
    }

    TEST_CASE("Ender returning a value is called and its result ignored") {
        nk_context ctx{};
        g_calls.clear();
        { bool_ender_guard guard(nkx::context_ref{&ctx}); }
        REQUIRE(g_calls.size() == 1);
        CHECK(g_calls[0].id == 3);
    }

    // =========================================================================
    // Lifetime
    // =========================================================================

    TEST_CASE("nested guards end in reverse order") {
        nk_context ctx{};
        g_calls.clear();
        {
            always_guard outer(nkx::context_ref{&ctx}, true);
            other_guard inner(nkx::context_ref{&ctx});
        }
        REQUIRE(g_calls.size() == 2);
        CHECK(g_calls[0].id == 2); // inner first
        CHECK(g_calls[1].id == 1);
    }

    TEST_CASE("returned by value from a factory ends exactly once") {
        nk_context ctx{};
        g_calls.clear();
        {
            auto guard = make_guard(nkx::context_ref{&ctx});
            CHECK(static_cast<bool>(guard));
            CHECK(g_calls.empty());
        }
        CHECK(g_calls.size() == 1);
    }

    TEST_CASE("ends during exception unwinding") {
        nk_context ctx{};
        g_calls.clear();
        CHECK_THROWS_AS(throw_inside_scope(nkx::context_ref{&ctx}), std::runtime_error);
        CHECK(g_calls.size() == 1);
    }

    // =========================================================================
    // With real Nuklear scopes
    // =========================================================================

    TEST_CASE("window and group scopes leave Nuklear balanced") {
        const auto font = make_font();
        nk_context ctx{};
        REQUIRE(nk_init_default(&ctx, &font));
        const nkx::context_ref ref(&ctx);

        for (int frame = 0; frame < 2; ++frame) {
            nk_input_begin(ref);
            nk_input_end(ref);
            {
                window_scope window(ref, "Window", NK_WINDOW_BORDER | NK_WINDOW_TITLE);
                REQUIRE(static_cast<bool>(window));
                CHECK(ctx.current != nullptr);

                nk_layout_row_dynamic(ref, 100, 1);
                {
                    group_scope group(ref, "Group");
                    CHECK(static_cast<bool>(group));
                    nk_layout_row_dynamic(ref, 20, 1);
                    nk_label(ref, "inside group", NK_TEXT_LEFT);
                }
                nk_label(ref, "after group", NK_TEXT_LEFT);
            }
            CHECK(ctx.current == nullptr); // nk_end ran
            nk_clear(ref);
        }

        nk_free(&ctx);
    }

    TEST_CASE("window scope ends even when begin returns false") {
        const auto font = make_font();
        nk_context ctx{};
        REQUIRE(nk_init_default(&ctx, &font));
        const nkx::context_ref ref(&ctx);

        // Create the window, then minimize it so the next nk_begin returns false
        nk_input_begin(ref);
        nk_input_end(ref);
        { window_scope window(ref, "Minimized", NK_WINDOW_MINIMIZABLE | NK_WINDOW_TITLE); }
        nk_clear(ref);
        nk_window_collapse(ref, "Minimized", NK_MINIMIZED);

        nk_input_begin(ref);
        nk_input_end(ref);
        {
            window_scope window(ref, "Minimized", NK_WINDOW_MINIMIZABLE | NK_WINDOW_TITLE);
            CHECK_FALSE(static_cast<bool>(window));
        }
        CHECK(ctx.current == nullptr); // nk_end still ran; otherwise Nuklear would assert on the next begin
        nk_clear(ref);

        nk_free(&ctx);
    }

    TEST_CASE("style scope restores the pushed value") {
        const auto font = make_font();
        nk_context ctx{};
        REQUIRE(nk_init_default(&ctx, &font));
        const nkx::context_ref ref(&ctx);

        float& border = ctx.style.window.border;
        const float original = border;
        {
            style_float_scope outer(ref, &border, original + 1.0f);
            CHECK(static_cast<bool>(outer));
            CHECK(border == doctest::Approx(original + 1.0f));
            {
                style_float_scope inner(ref, &border, original + 2.0f);
                CHECK(border == doctest::Approx(original + 2.0f));
            }
            CHECK(border == doctest::Approx(original + 1.0f));
        }
        CHECK(border == doctest::Approx(original));
        CHECK(ctx.stacks.floats.head == 0);

        nk_free(&ctx);
    }
}
