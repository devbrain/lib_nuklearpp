/**
 * @file test_context.cc
 * @brief Unit tests for nkx::context_ref
 */

#include <doctest/doctest.h>
#include <nuklearpp/context.hh>

#include <cstdlib>
#include <memory>
#include <new>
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

    // Runs one frame drawing a window with a label; returns whether the window was open
    bool frame(nk_context* ctx, const char* name) {
        nk_input_begin(ctx);
        nk_input_end(ctx);
        const bool open = nk_begin(ctx, name, nk_rect(10, 10, 200, 150), NK_WINDOW_BORDER | NK_WINDOW_TITLE) != 0;
        if (open) {
            nk_layout_row_dynamic(ctx, 25, 1);
            nk_label(ctx, "label", NK_TEXT_LEFT);
        }
        nk_end(ctx);
        return open;
    }

    // Takes the handle by value, the way drawing code will
    bool draw(nkx::context_ref ctx, const char* name) {
        return frame(ctx, name);
    }

    int count_commands(nk_context* ctx) {
        int n = 0;
        const struct nk_command* cmd = nullptr;
        nk_foreach(cmd, ctx) {
            ++n;
        }
        return n;
    }

    constinit nk_context static_ctx{};
}

TEST_SUITE("nuklearpp_context") {

    TEST_CASE("type traits") {
        // A pointer-sized value type, cheap to pass by value
        static_assert(std::is_trivially_copyable_v<nkx::context_ref>);
        static_assert(std::is_trivially_destructible_v<nkx::context_ref>);
        static_assert(sizeof(nkx::context_ref) == sizeof(nk_context*));

        // No null handles; a raw context converts (raw Nuklear and the wrapper mix: §25.4), a null literal doesn't
        static_assert(!std::is_default_constructible_v<nkx::context_ref>);
        static_assert(std::is_nothrow_constructible_v<nkx::context_ref, nk_context*>);
        static_assert(std::is_convertible_v<nk_context*, nkx::context_ref>);
        static_assert(std::is_convertible_v<nk_context&, nkx::context_ref>);
        static_assert(!std::is_convertible_v<std::nullptr_t, nkx::context_ref>);

        // Converts back to the raw pointer for the C API
        static_assert(std::is_convertible_v<nkx::context_ref, nk_context*>);
        static_assert(std::is_convertible_v<const nkx::context_ref&, nk_context*>);
        CHECK(true);
    }

    TEST_CASE("usable in constant expressions") {
        constexpr nkx::context_ref a(&static_ctx);
        constexpr nkx::context_ref b(&static_ctx);
        static_assert(a.native() == &static_ctx);
        static_assert(a == b);
        CHECK(true);
    }

    TEST_CASE("copies and equality refer to the same context") {
        nk_context x{};
        nk_context y{};
        const nkx::context_ref rx(&x);
        const nkx::context_ref rx2 = rx;
        const nkx::context_ref ry(&y);

        CHECK(rx2.native() == &x);
        CHECK(rx == rx2);
        CHECK(rx != ry);
    }

    TEST_CASE("works with a stack-allocated context") {
        const auto font = make_font();
        nk_context ctx{};
        REQUIRE(nk_init_default(&ctx, &font));

        const nkx::context_ref ref(&ctx);
        CHECK(ref.native() == &ctx);
        CHECK(draw(ref, "Stack"));
        CHECK(nk_window_find(ref, "Stack") != nullptr);
        CHECK(count_commands(ref) > 0);
        nk_clear(ref);

        nk_free(&ctx);
    }

    TEST_CASE("works with a malloc-allocated context") {
        const auto font = make_font();
        auto* ctx = static_cast<nk_context*>(std::calloc(1, sizeof(nk_context)));
        REQUIRE(ctx != nullptr);
        REQUIRE(nk_init_default(ctx, &font));

        CHECK(draw(nkx::context_ref(ctx), "Malloc"));
        nk_clear(ctx);

        nk_free(ctx);
        std::free(ctx);
    }

    TEST_CASE("works with a heap-owned context") {
        const auto font = make_font();
        struct free_context {
            void operator()(nk_context* c) const noexcept {
                nk_free(c);
                delete c;
            }
        };
        std::unique_ptr<nk_context, free_context> owner(new nk_context{});
        REQUIRE(nk_init_default(owner.get(), &font));

        const nkx::context_ref ref(owner.get());
        CHECK(draw(ref, "Heap"));
        nk_clear(ref);
    }

    TEST_CASE("handles don't own: the context outlives them and state persists across frames") {
        const auto font = make_font();
        nk_context ctx{};
        REQUIRE(nk_init_default(&ctx, &font));

        nk_window* window = nullptr;
        {
            const nkx::context_ref first(&ctx);
            REQUIRE(draw(first, "Persistent"));
            nk_clear(first);
            window = nk_window_find(first, "Persistent");
            REQUIRE(window != nullptr);
        } // handle gone, context untouched

        const nkx::context_ref second(&ctx);
        REQUIRE(draw(second, "Persistent"));
        CHECK(nk_window_find(second, "Persistent") == window);
        nk_clear(second);

        nk_free(&ctx);
    }

    TEST_CASE("a context_ref compares with a raw context, both ways (§25 review)") {
        nk_context raw{};
        const nkx::context_ref ctx(&raw);
        CHECK(ctx == &raw);
        CHECK((&raw == ctx));
        CHECK_FALSE(ctx != &raw);
    }
}
