/**
 * @file test_conversions_color.cc
 * @brief Unit tests for nuklearpp color conversions (nk_color / nk_colorf)
 */

#include <doctest/doctest.h>
#include <nuklearpp/detail/color.hh>

#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>

namespace {
    struct rgba_u8 { std::uint8_t r, g, b, a; };
    struct rgba_int { int r, g, b, a; };
    struct rgba_unsigned { unsigned r, g, b, a; };
    struct rgba_float { float r, g, b, a; };
    struct rgba_double { double r, g, b, a; };
    struct rgb_u8 { std::uint8_t r, g, b; };
    struct rgb_float { float r, g, b; };
    struct rgb_double { double r, g, b; };
    struct full_rgba_u8 { std::uint8_t red, green, blue, alpha; };
    struct full_rgba_float { float red, green, blue, alpha; };
    struct full_rgb_u8 { std::uint8_t red, green, blue; };

    struct rgba_methods_float {
        float r_, g_, b_, a_;
        constexpr float r() const { return r_; }
        constexpr float g() const { return g_; }
        constexpr float b() const { return b_; }
        constexpr float a() const { return a_; }
    };
    struct rgb_methods_u8 {
        std::uint8_t r_, g_, b_;
        constexpr std::uint8_t r() const { return r_; }
        constexpr std::uint8_t g() const { return g_; }
        constexpr std::uint8_t b() const { return b_; }
    };
    struct full_rgba_methods_u8 {
        std::uint8_t r_, g_, b_, a_;
        constexpr std::uint8_t red() const { return r_; }
        constexpr std::uint8_t green() const { return g_; }
        constexpr std::uint8_t blue() const { return b_; }
        constexpr std::uint8_t alpha() const { return a_; }
    };
    struct full_rgb_methods_double {
        double r_, g_, b_;
        constexpr double red() const { return r_; }
        constexpr double green() const { return g_; }
        constexpr double blue() const { return b_; }
    };

    // Exposes both spellings: short `r/g/b/a` must win.
    struct both_spellings { std::uint8_t r, g, b, a, red, green, blue, alpha; };

    struct rg_only { float r, g; };
    struct vec_xy { float x, y; };
}

TEST_SUITE("nuklearpp_conversions_color") {

    // =========================================================================
    // Concepts
    // =========================================================================

    TEST_CASE("color concepts: individual shapes") {
        static_assert(nkx::detail::color_rgba_members_like<rgba_u8>);
        static_assert(nkx::detail::color_rgba_members_like<rgba_float>);
        static_assert(nkx::detail::color_rgba_members_like<struct nk_color>);
        static_assert(nkx::detail::color_rgba_members_like<struct nk_colorf>);
        static_assert(!nkx::detail::color_rgba_members_like<rgb_u8>);

        static_assert(nkx::detail::color_rgb_members_like<rgb_u8>);
        static_assert(nkx::detail::color_rgb_members_like<rgba_u8>); // rgba is a superset of rgb

        static_assert(nkx::detail::color_full_rgba_members_like<full_rgba_u8>);
        static_assert(!nkx::detail::color_full_rgba_members_like<full_rgb_u8>);
        static_assert(nkx::detail::color_full_rgb_members_like<full_rgb_u8>);

        static_assert(nkx::detail::color_rgba_methods_like<rgba_methods_float>);
        static_assert(!nkx::detail::color_rgba_methods_like<rgb_methods_u8>);
        static_assert(nkx::detail::color_rgb_methods_like<rgb_methods_u8>);
        static_assert(nkx::detail::color_full_rgba_methods_like<full_rgba_methods_u8>);
        static_assert(nkx::detail::color_full_rgb_methods_like<full_rgb_methods_double>);

        static_assert(nkx::detail::color_members_like<rgba_u8>);
        static_assert(!nkx::detail::color_members_like<rgba_methods_float>);
        static_assert(nkx::detail::color_methods_like<rgba_methods_float>);
        static_assert(!nkx::detail::color_methods_like<rgba_u8>);
    }

    TEST_CASE("color_like accepts every supported shape") {
        static_assert(nkx::detail::color_like<rgba_u8>);
        static_assert(nkx::detail::color_like<rgba_int>);
        static_assert(nkx::detail::color_like<rgba_unsigned>);
        static_assert(nkx::detail::color_like<rgba_float>);
        static_assert(nkx::detail::color_like<rgba_double>);
        static_assert(nkx::detail::color_like<rgb_u8>);
        static_assert(nkx::detail::color_like<rgb_float>);
        static_assert(nkx::detail::color_like<full_rgba_u8>);
        static_assert(nkx::detail::color_like<full_rgba_float>);
        static_assert(nkx::detail::color_like<full_rgb_u8>);
        static_assert(nkx::detail::color_like<rgba_methods_float>);
        static_assert(nkx::detail::color_like<rgb_methods_u8>);
        static_assert(nkx::detail::color_like<full_rgba_methods_u8>);
        static_assert(nkx::detail::color_like<full_rgb_methods_double>);
        static_assert(nkx::detail::color_like<both_spellings>);
        static_assert(nkx::detail::color_like<struct nk_color>);
        static_assert(nkx::detail::color_like<struct nk_colorf>);
        static_assert(nkx::detail::color_like<const rgba_u8&>);
    }

    TEST_CASE("color_like rejects non-colors") {
        static_assert(!nkx::detail::color_like<int>);
        static_assert(!nkx::detail::color_like<float*>);
        static_assert(!nkx::detail::color_like<rg_only>);
        static_assert(!nkx::detail::color_like<vec_xy>);
        static_assert(!nkx::detail::color_like<struct nk_vec2>);
        static_assert(!nkx::detail::color_like<struct nk_rect>);
        static_assert(!nkx::detail::color_like<std::string>);
    }

    TEST_CASE("color_has_alpha_v") {
        static_assert(nkx::detail::color_has_alpha_v<rgba_u8>);
        static_assert(nkx::detail::color_has_alpha_v<rgba_float>);
        static_assert(nkx::detail::color_has_alpha_v<full_rgba_u8>);
        static_assert(nkx::detail::color_has_alpha_v<rgba_methods_float>);
        static_assert(nkx::detail::color_has_alpha_v<full_rgba_methods_u8>);
        static_assert(nkx::detail::color_has_alpha_v<struct nk_color>);
        static_assert(nkx::detail::color_has_alpha_v<struct nk_colorf>);

        static_assert(!nkx::detail::color_has_alpha_v<rgb_u8>);
        static_assert(!nkx::detail::color_has_alpha_v<rgb_float>);
        static_assert(!nkx::detail::color_has_alpha_v<full_rgb_u8>);
        static_assert(!nkx::detail::color_has_alpha_v<rgb_methods_u8>);
        static_assert(!nkx::detail::color_has_alpha_v<full_rgb_methods_double>);
    }

    // =========================================================================
    // Component extraction
    // =========================================================================

    TEST_CASE("get_color_* extracts channels from every shape") {
        SUBCASE("short members") {
            const rgba_u8 c{1, 2, 3, 4};
            CHECK(nkx::detail::get_color_r(c) == 1);
            CHECK(nkx::detail::get_color_g(c) == 2);
            CHECK(nkx::detail::get_color_b(c) == 3);
            CHECK(nkx::detail::get_color_a(c) == 4);
        }
        SUBCASE("full-name members") {
            const full_rgba_u8 c{5, 6, 7, 8};
            CHECK(nkx::detail::get_color_r(c) == 5);
            CHECK(nkx::detail::get_color_g(c) == 6);
            CHECK(nkx::detail::get_color_b(c) == 7);
            CHECK(nkx::detail::get_color_a(c) == 8);
        }
        SUBCASE("short methods") {
            const rgba_methods_float c{0.1f, 0.2f, 0.3f, 0.4f};
            CHECK(nkx::detail::get_color_r(c) == doctest::Approx(0.1f));
            CHECK(nkx::detail::get_color_g(c) == doctest::Approx(0.2f));
            CHECK(nkx::detail::get_color_b(c) == doctest::Approx(0.3f));
            CHECK(nkx::detail::get_color_a(c) == doctest::Approx(0.4f));
        }
        SUBCASE("full-name methods") {
            const full_rgba_methods_u8 c{9, 10, 11, 12};
            CHECK(nkx::detail::get_color_r(c) == 9);
            CHECK(nkx::detail::get_color_g(c) == 10);
            CHECK(nkx::detail::get_color_b(c) == 11);
            CHECK(nkx::detail::get_color_a(c) == 12);
        }
        SUBCASE("short spelling takes precedence over full names") {
            const both_spellings c{1, 2, 3, 4, 101, 102, 103, 104};
            CHECK(nkx::detail::get_color_r(c) == 1);
            CHECK(nkx::detail::get_color_g(c) == 2);
            CHECK(nkx::detail::get_color_b(c) == 3);
            CHECK(nkx::detail::get_color_a(c) == 4);
        }
    }

    TEST_CASE("get_color_a defaults to opaque in the channel's own type") {
        const rgb_u8 b{0, 0, 0};
        const rgb_float f{0.0f, 0.0f, 0.0f};
        const rgb_double d{0.0, 0.0, 0.0};
        const full_rgb_methods_double fm{0.0, 0.0, 0.0};

        static_assert(std::is_same_v<decltype(nkx::detail::get_color_a(b)), std::uint8_t>);
        static_assert(std::is_same_v<decltype(nkx::detail::get_color_a(f)), float>);
        static_assert(std::is_same_v<decltype(nkx::detail::get_color_a(d)), double>);

        CHECK(nkx::detail::get_color_a(b) == 255);
        CHECK(nkx::detail::get_color_a(f) == doctest::Approx(1.0f));
        CHECK(nkx::detail::get_color_a(d) == doctest::Approx(1.0));
        CHECK(nkx::detail::get_color_a(fm) == doctest::Approx(1.0));
    }

    // =========================================================================
    // Signatures
    // =========================================================================

    TEST_CASE("return types and noexcept") {
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk(rgba_u8{})), struct nk_color>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk(rgba_float{})), struct nk_color>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk_f(rgba_u8{})), struct nk_colorf>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk_f(rgba_float{})), struct nk_colorf>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk_i(rgba_float{})), struct nk_color>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk_color(rgba_float{})), struct nk_color>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk_color_i(rgba_float{})), struct nk_color>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk_colorf(rgba_u8{})), struct nk_colorf>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk_color_f(rgba_u8{})), struct nk_colorf>);

        static_assert(noexcept(nkx::detail::to_nk(rgba_u8{})));
        static_assert(noexcept(nkx::detail::to_nk(rgba_float{})));
        static_assert(noexcept(nkx::detail::to_nk_f(rgba_u8{})));
        static_assert(noexcept(nkx::detail::to_nk_f(rgba_float{})));
    }

    // =========================================================================
    // to_nk: byte output
    // =========================================================================

    TEST_CASE("to_nk from integer channels passes values through") {
        SUBCASE("uint8_t rgba") {
            auto c = nkx::detail::to_nk(rgba_u8{255, 128, 0, 200});
            CHECK(c.r == 255);
            CHECK(c.g == 128);
            CHECK(c.b == 0);
            CHECK(c.a == 200);
        }
        SUBCASE("int rgba") {
            auto c = nkx::detail::to_nk(rgba_int{200, 150, 100, 250});
            CHECK(c.r == 200);
            CHECK(c.g == 150);
            CHECK(c.b == 100);
            CHECK(c.a == 250);
        }
        SUBCASE("unsigned rgba") {
            auto c = nkx::detail::to_nk(rgba_unsigned{0, 1, 254, 255});
            CHECK(c.r == 0);
            CHECK(c.g == 1);
            CHECK(c.b == 254);
            CHECK(c.a == 255);
        }
        SUBCASE("rgb-only defaults alpha to 255") {
            auto c = nkx::detail::to_nk(rgb_u8{128, 64, 32});
            CHECK(c.r == 128);
            CHECK(c.g == 64);
            CHECK(c.b == 32);
            CHECK(c.a == 255);
        }
        SUBCASE("full-name members") {
            auto c = nkx::detail::to_nk(full_rgba_u8{10, 20, 30, 40});
            CHECK(c.r == 10);
            CHECK(c.g == 20);
            CHECK(c.b == 30);
            CHECK(c.a == 40);

            auto rgb = nkx::detail::to_nk(full_rgb_u8{1, 2, 3});
            CHECK(rgb.a == 255);
        }
        SUBCASE("methods") {
            auto c = nkx::detail::to_nk(rgb_methods_u8{50, 60, 70});
            CHECK(c.r == 50);
            CHECK(c.g == 60);
            CHECK(c.b == 70);
            CHECK(c.a == 255);

            auto f = nkx::detail::to_nk(full_rgba_methods_u8{100, 150, 200, 250});
            CHECK(f.r == 100);
            CHECK(f.g == 150);
            CHECK(f.b == 200);
            CHECK(f.a == 250);
        }
        SUBCASE("native nk_color is returned unchanged") {
            struct nk_color n{12, 34, 56, 78};
            auto c = nkx::detail::to_nk(n);
            CHECK(c.r == 12);
            CHECK(c.g == 34);
            CHECK(c.b == 56);
            CHECK(c.a == 78);
        }
    }

    TEST_CASE("to_nk from floating channels scales and rounds") {
        SUBCASE("float rgba") {
            auto c = nkx::detail::to_nk(rgba_float{1.0f, 0.5f, 0.0f, 0.8f});
            CHECK(c.r == 255);
            CHECK(c.g == 128); // 127.5 rounds up
            CHECK(c.b == 0);
            CHECK(c.a == 204); // 204.0
        }
        SUBCASE("double rgba") {
            auto c = nkx::detail::to_nk(rgba_double{0.25, 0.75, 1.0, 0.0});
            CHECK(c.r == 64);  // 63.75 rounds up
            CHECK(c.g == 191); // 191.25 rounds down
            CHECK(c.b == 255);
            CHECK(c.a == 0);
        }
        SUBCASE("rgb-only float defaults alpha to 255") {
            auto c = nkx::detail::to_nk(rgb_float{0.1f, 0.2f, 0.3f});
            CHECK(c.r == 26);
            CHECK(c.g == 51);
            CHECK(c.b == 77);
            CHECK(c.a == 255);

            auto d = nkx::detail::to_nk(full_rgb_methods_double{0.0, 0.0, 0.0});
            CHECK(d.a == 255);
        }
        SUBCASE("float methods and full names") {
            auto m = nkx::detail::to_nk(rgba_methods_float{0.2f, 0.4f, 0.6f, 0.8f});
            CHECK(m.r == 51);
            CHECK(m.g == 102);
            CHECK(m.b == 153);
            CHECK(m.a == 204);

            auto fn = nkx::detail::to_nk(full_rgba_float{0.0f, 1.0f, 0.5f, 1.0f});
            CHECK(fn.r == 0);
            CHECK(fn.g == 255);
            CHECK(fn.b == 128);
            CHECK(fn.a == 255);
        }
        SUBCASE("native nk_colorf converts to bytes") {
            struct nk_colorf n{0.1f, 0.2f, 0.3f, 0.4f};
            auto c = nkx::detail::to_nk(n);
            CHECK(c.r == 26);
            CHECK(c.g == 51);
            CHECK(c.b == 77);
            CHECK(c.a == 102);
        }
        SUBCASE("rounding threshold just below / at half a step") {
            // x * 255 just below 0.5 rounds to 0, at 0.5 rounds to 1
            auto lo = nkx::detail::to_nk(rgb_double{0.49 / 255.0, 0.51 / 255.0, 254.49 / 255.0});
            CHECK(lo.r == 0);
            CHECK(lo.g == 1);
            CHECK(lo.b == 254);
        }
    }

    TEST_CASE("to_nk clamps out-of-range floating channels") {
        auto c = nkx::detail::to_nk(rgba_float{-0.5f, 1.5f, 2.0f, -1.0f});
        CHECK(c.r == 0);
        CHECK(c.g == 255);
        CHECK(c.b == 255);
        CHECK(c.a == 0);

        auto big = nkx::detail::to_nk(rgba_double{1.0e9, -1.0e9, 1.0e-9, 1.0000001});
        CHECK(big.r == 255);
        CHECK(big.g == 0);
        CHECK(big.b == 0);
        CHECK(big.a == 255);

        constexpr float inf = std::numeric_limits<float>::infinity();
        auto infs = nkx::detail::to_nk(rgba_float{inf, -inf, inf, -inf});
        CHECK(infs.r == 255);
        CHECK(infs.g == 0);
        CHECK(infs.b == 255);
        CHECK(infs.a == 0);
    }

    TEST_CASE("to_nk maps NaN floating channels to 0") {
        constexpr float fnan = std::numeric_limits<float>::quiet_NaN();
        constexpr double dnan = std::numeric_limits<double>::quiet_NaN();
        auto c = nkx::detail::to_nk(rgba_float{fnan, 0.5f, fnan, fnan});
        CHECK(c.r == 0);
        CHECK(c.g == 128);
        CHECK(c.b == 0);
        CHECK(c.a == 0);

        auto d = nkx::detail::to_nk(rgb_double{dnan, dnan, 1.0});
        CHECK(d.r == 0);
        CHECK(d.g == 0);
        CHECK(d.b == 255);
        CHECK(d.a == 255);
    }

    TEST_CASE("to_nk clamps out-of-range integer channels") {
        SUBCASE("signed int") {
            auto c = nkx::detail::to_nk(rgba_int{300, -1, 256, std::numeric_limits<int>::min()});
            CHECK(c.r == 255);
            CHECK(c.g == 0);
            CHECK(c.b == 255);
            CHECK(c.a == 0);

            auto m = nkx::detail::to_nk(rgba_int{std::numeric_limits<int>::max(), 255, 0, 1000});
            CHECK(m.r == 255);
            CHECK(m.g == 255);
            CHECK(m.b == 0);
            CHECK(m.a == 255);
        }
        SUBCASE("unsigned") {
            auto c = nkx::detail::to_nk(rgba_unsigned{256, 0xFFFFFFFFu, 255, 1});
            CHECK(c.r == 255);
            CHECK(c.g == 255);
            CHECK(c.b == 255);
            CHECK(c.a == 1);
        }
        SUBCASE("signed char channels below zero") {
            struct rgb_i8 { std::int8_t r, g, b; };
            auto c = nkx::detail::to_nk(rgb_i8{-128, 0, 127});
            CHECK(c.r == 0);
            CHECK(c.g == 0);
            CHECK(c.b == 127);
            CHECK(c.a == 255);
        }
    }

    TEST_CASE("color_channel_to_byte") {
        static_assert(nkx::detail::color_channel_to_byte(0.0f) == 0);
        static_assert(nkx::detail::color_channel_to_byte(1.0) == 255);
        static_assert(nkx::detail::color_channel_to_byte(0.5f) == 128);
        static_assert(nkx::detail::color_channel_to_byte(-3.0) == 0);
        static_assert(nkx::detail::color_channel_to_byte(std::numeric_limits<float>::quiet_NaN()) == 0);
        static_assert(nkx::detail::color_channel_to_byte(nk_byte{200}) == 200);
        static_assert(nkx::detail::color_channel_to_byte(-5) == 0);
        static_assert(nkx::detail::color_channel_to_byte(512) == 255);
        static_assert(nkx::detail::color_channel_to_byte(std::uint16_t{300}) == 255);
        static_assert(nkx::detail::color_channel_to_byte(std::int8_t{-1}) == 0);
        static_assert(nkx::detail::color_channel_to_byte(std::uint64_t{42}) == 42);
        static_assert(noexcept(nkx::detail::color_channel_to_byte(1.0f)));
        CHECK(true);
    }

    // =========================================================================
    // to_nk_f: float output
    // =========================================================================

    TEST_CASE("to_nk_f from integer channels normalizes to [0, 1]") {
        SUBCASE("uint8_t rgba") {
            auto c = nkx::detail::to_nk_f(rgba_u8{255, 128, 0, 200});
            CHECK(c.r == doctest::Approx(1.0f));
            CHECK(c.g == doctest::Approx(128.0f / 255.0f));
            CHECK(c.b == doctest::Approx(0.0f));
            CHECK(c.a == doctest::Approx(200.0f / 255.0f));
        }
        SUBCASE("int rgba") {
            auto c = nkx::detail::to_nk_f(rgba_int{51, 102, 153, 204});
            CHECK(c.r == doctest::Approx(0.2f));
            CHECK(c.g == doctest::Approx(0.4f));
            CHECK(c.b == doctest::Approx(0.6f));
            CHECK(c.a == doctest::Approx(0.8f));
        }
        SUBCASE("rgb-only defaults alpha to 1.0") {
            auto c = nkx::detail::to_nk_f(rgb_u8{0, 0, 0});
            CHECK(c.a == doctest::Approx(1.0f));

            auto m = nkx::detail::to_nk_f(rgb_methods_u8{255, 255, 255});
            CHECK(m.r == doctest::Approx(1.0f));
            CHECK(m.a == doctest::Approx(1.0f));
        }
        SUBCASE("full-name methods") {
            auto c = nkx::detail::to_nk_f(full_rgba_methods_u8{0, 51, 255, 0});
            CHECK(c.r == doctest::Approx(0.0f));
            CHECK(c.g == doctest::Approx(0.2f));
            CHECK(c.b == doctest::Approx(1.0f));
            CHECK(c.a == doctest::Approx(0.0f));
        }
        SUBCASE("out-of-range integers are clamped before normalizing") {
            auto c = nkx::detail::to_nk_f(rgba_int{300, -20, 1000, 128});
            CHECK(c.r == doctest::Approx(1.0f));
            CHECK(c.g == doctest::Approx(0.0f));
            CHECK(c.b == doctest::Approx(1.0f));
            CHECK(c.a == doctest::Approx(128.0f / 255.0f));
        }
        SUBCASE("native nk_color converts to floats") {
            struct nk_color n{12, 34, 56, 78};
            auto c = nkx::detail::to_nk_f(n);
            CHECK(c.r == doctest::Approx(12.0f / 255.0f));
            CHECK(c.g == doctest::Approx(34.0f / 255.0f));
            CHECK(c.b == doctest::Approx(56.0f / 255.0f));
            CHECK(c.a == doctest::Approx(78.0f / 255.0f));
        }
    }

    TEST_CASE("to_nk_f from floating channels copies values without clamping") {
        SUBCASE("float rgba") {
            auto c = nkx::detail::to_nk_f(rgba_float{1.0f, 0.5f, 0.0f, 0.8f});
            CHECK(c.r == doctest::Approx(1.0f));
            CHECK(c.g == doctest::Approx(0.5f));
            CHECK(c.b == doctest::Approx(0.0f));
            CHECK(c.a == doctest::Approx(0.8f));
        }
        SUBCASE("double rgb defaults alpha to 1.0") {
            auto c = nkx::detail::to_nk_f(rgb_double{0.125, 0.25, 0.5});
            CHECK(c.r == doctest::Approx(0.125f));
            CHECK(c.g == doctest::Approx(0.25f));
            CHECK(c.b == doctest::Approx(0.5f));
            CHECK(c.a == doctest::Approx(1.0f));
        }
        SUBCASE("HDR / out-of-range values are preserved") {
            auto c = nkx::detail::to_nk_f(rgba_float{2.5f, -0.5f, 0.0f, 1.0f});
            CHECK(c.r == doctest::Approx(2.5f));
            CHECK(c.g == doctest::Approx(-0.5f));
        }
        SUBCASE("native nk_colorf is returned unchanged") {
            struct nk_colorf n{0.1f, 0.2f, 0.3f, 0.4f};
            auto c = nkx::detail::to_nk_f(n);
            CHECK(c.r == doctest::Approx(0.1f));
            CHECK(c.g == doctest::Approx(0.2f));
            CHECK(c.b == doctest::Approx(0.3f));
            CHECK(c.a == doctest::Approx(0.4f));
        }
    }

    // =========================================================================
    // Round trips & consistency with Nuklear
    // =========================================================================

    TEST_CASE("byte -> float -> byte round trip is lossless for all 256 values") {
        int mismatches = 0;
        for (int i = 0; i <= 255; ++i) {
            const auto v = static_cast<nk_byte>(i);
            struct nk_color in{v, v, v, v};
            auto out = nkx::detail::to_nk(nkx::detail::to_nk_f(in));
            if (out.r != v || out.g != v || out.b != v || out.a != v) {
                ++mismatches;
            }
        }
        CHECK(mismatches == 0);
    }

    TEST_CASE("float -> byte matches Nuklear's own nk_rgba_cf for in-range values") {
        int mismatches = 0;
        for (int i = 0; i <= 1000; ++i) {
            const float v = static_cast<float>(i) / 1000.0f;
            struct nk_colorf cf{v, v, v, v};
            auto ours = nkx::detail::to_nk(cf);
            auto theirs = nk_rgba_cf(cf);
            // Nuklear truncates (no +0.5), so allow at most one step of difference
            const int diff = ours.r - theirs.r;
            if (diff < 0 || diff > 1) {
                ++mismatches;
            }
        }
        CHECK(mismatches == 0);
    }

    TEST_CASE("byte -> float matches Nuklear's own nk_color_cf") {
        for (int i = 0; i <= 255; i += 17) {
            const auto v = static_cast<nk_byte>(i);
            struct nk_color c{v, static_cast<nk_byte>(255 - i), v, 255};
            auto ours = nkx::detail::to_nk_f(c);
            auto theirs = nk_color_cf(c);
            CHECK(ours.r == doctest::Approx(theirs.r));
            CHECK(ours.g == doctest::Approx(theirs.g));
            CHECK(ours.b == doctest::Approx(theirs.b));
            CHECK(ours.a == doctest::Approx(theirs.a));
        }
    }

    // =========================================================================
    // Aliases & constexpr
    // =========================================================================

    TEST_CASE("named aliases match to_nk / to_nk_f") {
        const rgba_float f{0.3f, 0.6f, 0.9f, 0.5f};
        const auto base = nkx::detail::to_nk(f);
        for (const auto& c : {nkx::detail::to_nk_color(f), nkx::detail::to_nk_i(f), nkx::detail::to_nk_color_i(f)}) {
            CHECK(c.r == base.r);
            CHECK(c.g == base.g);
            CHECK(c.b == base.b);
            CHECK(c.a == base.a);
        }

        const rgba_u8 b{10, 20, 30, 40};
        const auto base_f = nkx::detail::to_nk_f(b);
        for (const auto& c : {nkx::detail::to_nk_colorf(b), nkx::detail::to_nk_color_f(b)}) {
            CHECK(c.r == doctest::Approx(base_f.r));
            CHECK(c.g == doctest::Approx(base_f.g));
            CHECK(c.b == doctest::Approx(base_f.b));
            CHECK(c.a == doctest::Approx(base_f.a));
        }
    }

    TEST_CASE("color conversions are constexpr") {
        constexpr auto a = nkx::detail::to_nk(rgba_u8{255, 128, 0, 1});
        static_assert(a.r == 255 && a.g == 128 && a.b == 0 && a.a == 1);

        constexpr auto b = nkx::detail::to_nk(rgb_float{1.0f, 0.5f, -1.0f});
        static_assert(b.r == 255 && b.g == 128 && b.b == 0 && b.a == 255);

        constexpr auto c = nkx::detail::to_nk(rgba_methods_float{0.0f, 0.0f, 0.0f, 0.0f});
        static_assert(c.a == 0);

        constexpr auto d = nkx::detail::to_nk_f(rgb_methods_u8{255, 0, 255});
        static_assert(d.r == 1.0f && d.g == 0.0f && d.b == 1.0f && d.a == 1.0f);

        constexpr auto e = nkx::detail::to_nk_f(rgba_double{0.5, 0.25, 0.125, 1.0});
        static_assert(e.r == 0.5f && e.g == 0.25f && e.b == 0.125f && e.a == 1.0f);

        constexpr struct nk_color native{1, 2, 3, 4};
        constexpr auto id = nkx::detail::to_nk(native);
        static_assert(id.r == 1 && id.g == 2 && id.b == 3 && id.a == 4);
        CHECK(true);
    }
}
