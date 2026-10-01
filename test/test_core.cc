/**
 * @file test_core.cc
 * @brief Unit tests for core nuklearpp (completely independent of SDL3)
 */

#include <doctest/doctest.h>
#include <nuklearpp/nuklearpp.hh>

TEST_SUITE("nuklearpp_core") {
    TEST_CASE("version check") {
        CHECK(!nuklearpp::version().empty());
        CHECK(nuklearpp::version() == "0.1.0");
    }

    TEST_CASE("expected error type check") {
        nuklearpp::expected<int, nuklearpp::error_type> exp = 42;
        CHECK(exp.has_value());
        CHECK(*exp == 42);

        nuklearpp::result res = {};
        CHECK(res.has_value());
    }

    TEST_CASE("pure nuklear context and widgets without any backend") {
        struct nk_user_font font;
        font.userdata.ptr = nullptr;
        font.height = 12.0f;
        font.width = [](nk_handle, float, const char*, int len) -> float {
            return static_cast<float>(len) * 8.0f;
        };

        struct nk_context ctx;
        CHECK(nk_init_default(&ctx, &font));

        // Test Nuklear immediate-mode window layout
        if (nk_begin(&ctx, "CoreTest", nk_rect(10, 10, 200, 150), NK_WINDOW_BORDER)) {
            nk_layout_row_dynamic(&ctx, 25, 1);
            nk_label(&ctx, "Pure Nuklear", NK_TEXT_LEFT);
        }
        nk_end(&ctx);

        nk_free(&ctx);
    }
}
