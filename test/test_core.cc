/**
 * @file test_core.cc
 * @brief Unit tests for core nuklearpp (completely independent of SDL3)
 */

#include <doctest/doctest.h>
#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/allocator/simple_allocator.hh>
#include <array>
#include <cstring>
#include <new>
#include <set>

namespace {
    /// Counts its blocks, and a free of one it doesn't hold
    struct counting_allocator final : nkx::generic_allocator {
        std::set<void*> live;
        int stray_frees = 0;

        void* allocate(std::size_t bytes, std::size_t alignment) override {
            void* p = ::operator new(bytes, std::align_val_t{alignment});
            live.insert(p);
            return p;
        }
        void deallocate(void* p, std::size_t, std::size_t alignment) override {
            if (live.erase(p) == 0) {
                ++stray_frees; // (not ours, or freed already: left alone)
                return;
            }
            ::operator delete(p, std::align_val_t{alignment});
        }
    };
}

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

    TEST_CASE("a generic_allocator serves a Nuklear buffer that grows: its contents kept, each block freed once") {
        counting_allocator alloc;
        struct nk_buffer buf;
        nk_buffer_init(&buf, alloc.get(), 16);
        std::array<unsigned char, 1000> data{};
        for (std::size_t i = 0; i < data.size(); ++i) {
            data[i] = static_cast<unsigned char>(i * 7);
        }
        for (std::size_t i = 0; i < data.size(); i += 100) {
            nk_buffer_push(&buf, NK_BUFFER_FRONT, data.data() + i, 100, 1); // grows it, several times
        }
        CHECK(buf.allocated == data.size());
        CHECK(std::memcmp(nk_buffer_memory_const(&buf), data.data(), data.size()) == 0);
        nk_buffer_free(&buf);
        CHECK(alloc.stray_frees == 0);
        CHECK(alloc.live.empty());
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

        // A request naming an old block (Nuklear growing a buffer) is a new block: the old one stays, as Nuklear
        // copies and frees it itself
        void* grown = nk_alloc->alloc(nk_alloc->userdata, ptr, 128);
        REQUIRE(grown != nullptr);
        CHECK(grown != ptr);
        CHECK(static_cast<unsigned char*>(ptr)[63] == 0xAB);
        std::memset(grown, 0xCD, 128);

        nk_alloc->free(nk_alloc->userdata, ptr);
        nk_alloc->free(nk_alloc->userdata, grown);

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
