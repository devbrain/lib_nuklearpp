/**
 * @file test_core.cc
 * @brief Unit tests for core nuklearpp (completely independent of SDL3)
 */

#include <doctest/doctest.h>
#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/allocator/simple_allocator.hh>
#include <cstring>

TEST_SUITE("nuklearpp_core") {
    TEST_CASE("version check") {
        CHECK(!nkx::version().empty());
        CHECK(nkx::version() == NUKLEARPP_TEST_PROJECT_VERSION); // CMake's (§29.8)
    }

    TEST_CASE("expected error type check") {
        nkx::expected<int, nkx::error_type> exp = 42;
        CHECK(exp.has_value());
        CHECK(*exp == 42);

        nkx::expected<void, nkx::error_type> done = {};
        CHECK(done.has_value());
    }

    TEST_CASE("pure nuklear context and widgets without any backend") {
        nk_user_font font{};
        font.userdata.ptr = nullptr;
        font.height = 12.0f;
        font.width = [](nk_handle, float, const char*, int len) -> float {
            return static_cast<float>(len) * 8.0f;
        };

        nk_context ctx{};
        CHECK(nk_init_default(&ctx, &font));

        // Test Nuklear immediate-mode window layout
        if (nk_begin(&ctx, "CoreTest", nk_rect(10, 10, 200, 150), NK_WINDOW_BORDER)) {
            nk_layout_row_dynamic(&ctx, 25, 1);
            nk_label(&ctx, "Pure Nuklear", NK_TEXT_LEFT);
        }
        nk_end(&ctx);

        nk_free(&ctx);
    }

    TEST_CASE("simple_allocator basic allocation and context initialization") {
        nkx::simple_allocator alloc;
        nk_allocator* nk_alloc = alloc.get();
        REQUIRE(nk_alloc != nullptr);
        REQUIRE(nk_alloc->alloc != nullptr);
        REQUIRE(nk_alloc->free != nullptr);

        // Test raw allocation via Nuklear callback
        void* ptr = nk_alloc->alloc(nk_alloc->userdata, nullptr, 64);
        REQUIRE(ptr != nullptr);

        // Write to allocated memory to verify access
        std::memset(ptr, 0xAB, 64);

        // Test reallocation
        void* realloc_ptr = nk_alloc->alloc(nk_alloc->userdata, ptr, 128);
        REQUIRE(realloc_ptr != nullptr);
        auto* bytes = static_cast<unsigned char*>(realloc_ptr);
        CHECK(bytes[0] == 0xAB);
        CHECK(bytes[63] == 0xAB);

        // Test free
        nk_alloc->free(nk_alloc->userdata, realloc_ptr);

        // Test static get_default()
        nkx::simple_allocator& default_alloc = nkx::simple_allocator::get_default();
        CHECK(default_alloc.get() != nullptr);

        // Test initializing a Nuklear context with simple_allocator
        nk_user_font font{};
        font.userdata.ptr = nullptr;
        font.height = 12.0f;
        font.width = [](nk_handle, float, const char*, int len) -> float {
            return static_cast<float>(len) * 8.0f;
        };

        nk_context ctx{};
        CHECK(nk_init(&ctx, alloc.get(), &font));

        if (nk_begin(&ctx, "SimpleAllocTest", nk_rect(0, 0, 100, 100), NK_WINDOW_BORDER)) {
            nk_layout_row_dynamic(&ctx, 20, 1);
            nk_label(&ctx, "Allocated with simple_allocator", NK_TEXT_LEFT);
        }
        nk_end(&ctx);

        nk_free(&ctx);
    }
}
