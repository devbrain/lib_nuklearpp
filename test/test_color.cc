/**
 * @file test_color.cc
 * @brief nkx::color: its forms, conversions and helpers (docs/design/toolkit.md §30.6)
 */

#include <doctest/doctest.h>
#include <nuklearpp/color.hh>
#include <nuklearpp/label.hh>

#include <type_traits>

namespace {
    struct my_color {
        float r, g, b, a;
    };
}

TEST_SUITE("color") {
    TEST_CASE("a color of bytes: braces, hex, any color type; to Nuklear's") {
        constexpr nkx::color c{255, 128, 0};
        static_assert(c.a == 255);
        static_assert(nkx::color::hex(0xFF8000) == c);
        static_assert(nkx::color::rgba(1, 2, 3, 4).a == 4);
        static_assert(c.with_alpha(10) == nkx::color{255, 128, 0, 10});
        static_assert(c.inverted() == nkx::color{0, 127, 255});
        static_assert(c.with_alpha(10).inverted().a == 10); // the alpha kept
        constexpr struct nk_color n = c;
        static_assert(n.r == 255 && n.g == 128 && n.b == 0);
        constexpr nkx::color from_nk = nk_color{1, 2, 3, 4};
        static_assert(from_nk == nkx::color{1, 2, 3, 4});
        const nkx::color from_float = my_color{1.0f, 0.0f, 0.5f, 1.0f}; // a program's own, 0..1 floats
        CHECK(from_float.r == 255);
        CHECK(from_float.b >= 127);
        CHECK(from_float.b <= 128);
        const struct nk_colorf f = c;
        CHECK(f.r == doctest::Approx(1.0f));
    }

    TEST_CASE("HSV both ways") {
        const nkx::color red{255, 0, 0};
        const nkx::hsva h = red.to_hsva();
        CHECK(h.h == doctest::Approx(0.0f));
        CHECK(h.s == doctest::Approx(1.0f));
        CHECK(h.v == doctest::Approx(1.0f));
        CHECK(nkx::color::from_hsva({1.0f / 3.0f, 1.0f, 1.0f, 1.0f}) == nkx::color{0, 255, 0});
    }

    TEST_CASE("option fields hold an optional color: any color type, braces, or none") {
        const nkx::label_options a{.color = nk_rgb(10, 20, 30)};
        CHECK(a.color.has_value());
        const nkx::label_options b{.color = nkx::color{1, 2, 3}};
        CHECK(b.color->g == 2);
        const nkx::label_options none{};
        CHECK_FALSE(none.color.has_value());
        static_assert(!std::is_convertible_v<int, nkx::color>); // a number isn't a color
    }
}

#include <nuklearpp/canvas.hh>
#include <nuklearpp/font.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/input.hh>

#include "widget_frames.hh"

TEST_SUITE("geometry") {
    TEST_CASE("placing rectangles: aligned, centered, with a width or height, clamped into an area (§30.6)") {
        constexpr nkx::rect area{10, 20, 100, 50};
        static_assert(area.centered({20, 10}) == nkx::rect(50, 40, 20, 10));
        static_assert(area.aligned({20, 10}, nkx::align::right | nkx::align::bottom) == nkx::rect(90, 60, 20, 10));
        static_assert(area.aligned({20, 10}, nkx::align::center) == nkx::rect(50, 20, 20, 10)); // top: left out
        static_assert(area.with_height(5) == nkx::rect(10, 20, 100, 5));
        static_assert(area.with_width(5) == nkx::rect(10, 20, 5, 50));
        static_assert(nkx::rect(100, 60, 30, 20).clamped_into(area) == nkx::rect(80, 50, 30, 20));
        static_assert(area.moved(nkx::point(1, 2)) == nkx::rect(11, 22, 100, 50));
        static_assert(-nkx::point(1, -2) == nkx::point(-1, 2));
        static_assert(nkx::rect(0, 0, 0, 5).empty() && !area.empty());
        // A centering offset rounds down, also when the inner rectangle is the bigger (it overhangs evenly)
        static_assert(nkx::rect(0, 0, 10, 10).centered({15, 15}) == nkx::rect(-3, -3, 15, 15));
        static_assert(nkx::rect(0, 0, 10, 10).centered({5, 5}) == nkx::rect(2, 2, 5, 5));
        CHECK(true);
    }
}

TEST_SUITE("font") {
    TEST_CASE("ellipsize and wrap_text in core; font_ref compares (§30.6)") {
        const nk_user_font font = test_support::make_font(); // 8 pixels a byte
        CHECK(nkx::ellipsize(&font, "abcd", 40) == "abcd"); // fits
        CHECK(nkx::ellipsize(&font, "abcdefghij", 48) == "abc..."); // 6 bytes: 48
        // (§31.16) never wider than asked: dots alone, fewer dots, nothing; whole UTF-8 characters
        CHECK(nkx::ellipsize(&font, "abcdefghij", 24) == "...");
        CHECK(nkx::ellipsize(&font, "abcdefghij", 31) == "...");
        CHECK(nkx::ellipsize(&font, "abcdefghij", 17) == "..");
        CHECK(nkx::ellipsize(&font, "abcdefghij", 7) == "");
        CHECK(nkx::ellipsize(&font, "abcdefghij", 79) == "abcdef..."); // (80 would fit it whole)
        CHECK(nkx::ellipsize(&font, "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9", 50) == "\xC3\xA9..."); // (2 bytes each: 16 px)
        for (float w = 0; w < 90; w += 1) {
            CHECK(nkx::text_width(&font, nkx::ellipsize(&font, "abcdefghij", w)) <= w);
        }
        const auto lines = nkx::wrap_text(&font, "aaa bbb ccc", 60);
        CHECK(lines.size() == 2);
        const nkx::font_ref a = &font;
        CHECK(a == nkx::font_ref(font));
        CHECK_FALSE(a == nullptr);
    }
}
