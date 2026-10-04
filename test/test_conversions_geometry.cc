/**
 * @file test_conversions_geometry.cc
 * @brief Unit tests for nuklearpp geometry conversions (vector2, size, rect)
 */

#include <doctest/doctest.h>
#include <nuklearpp/detail/geometry.hh>

#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>

namespace {
    // -------------------------------------------------------------------------
    // Vector2 fixtures
    // -------------------------------------------------------------------------
    struct vec_float { float x; float y; };
    struct vec_double { double x; double y; };
    struct vec_int { int x; int y; };
    struct vec_short { short x; short y; };
    struct vec_u8 { std::uint8_t x; std::uint8_t y; };
    struct vec_mixed { int x; double y; };

    struct vec_methods_float {
        float x_, y_;
        constexpr float x() const { return x_; }
        constexpr float y() const { return y_; }
    };

    struct vec_methods_int {
        int x_, y_;
        constexpr int x() const { return x_; }
        constexpr int y() const { return y_; }
    };

    struct vec_non_const_methods {
        float x_, y_;
        float x() { return x_; }
        float y() { return y_; }
    };

    struct only_x { float x; };
    struct vec_string_members { std::string x; std::string y; };

    // -------------------------------------------------------------------------
    // Size fixtures
    // -------------------------------------------------------------------------
    struct size_wh { float w; float h; };
    struct size_width_height { int width; int height; };
    struct size_wh_methods {
        short w_, h_;
        constexpr short w() const { return w_; }
        constexpr short h() const { return h_; }
    };
    struct size_width_height_methods {
        double width_, height_;
        constexpr double width() const { return width_; }
        constexpr double height() const { return height_; }
    };
    // Has both spellings: the short `w/h` form must win.
    struct size_both { float w; float h; float width; float height; };
    struct only_w { float w; };

    // -------------------------------------------------------------------------
    // Rect fixtures
    // -------------------------------------------------------------------------
    struct rect_wh { float x; float y; float w; float h; };
    struct rect_width_height { int x; int y; int width; int height; };
    struct rect_wh_methods {
        float x_, y_, w_, h_;
        constexpr float x() const { return x_; }
        constexpr float y() const { return y_; }
        constexpr float w() const { return w_; }
        constexpr float h() const { return h_; }
    };
    struct rect_width_height_methods {
        short x_, y_, w_, h_;
        constexpr short x() const { return x_; }
        constexpr short y() const { return y_; }
        constexpr short width() const { return w_; }
        constexpr short height() const { return h_; }
    };
    // Position via members, extents via methods.
    struct rect_mixed {
        int x, y;
        int w_, h_;
        constexpr int width() const { return w_; }
        constexpr int height() const { return h_; }
    };
    // Has both spellings: the short `w/h` form must win.
    struct rect_both { float x; float y; float w; float h; float width; float height; };

    template<typename T>
    concept size_convertible = requires(const T& t) {
        nkx::detail::to_nk_size(t);
        nkx::detail::to_nk_size_i(t);
    };
}

TEST_SUITE("nuklearpp_conversions_geometry") {

    // =========================================================================
    // Concepts
    // =========================================================================

    TEST_CASE("vector2 concepts") {
        SUBCASE("member-based types") {
            static_assert(nkx::detail::vector2_members_like<vec_float>);
            static_assert(nkx::detail::vector2_members_like<vec_double>);
            static_assert(nkx::detail::vector2_members_like<vec_int>);
            static_assert(nkx::detail::vector2_members_like<vec_short>);
            static_assert(nkx::detail::vector2_members_like<vec_u8>);
            static_assert(nkx::detail::vector2_members_like<vec_mixed>);
            static_assert(nkx::detail::vector2_members_like<struct nk_vec2>);
            static_assert(nkx::detail::vector2_members_like<struct nk_vec2i>);
            static_assert(!nkx::detail::vector2_methods_like<vec_float>);
        }

        SUBCASE("method-based types") {
            static_assert(nkx::detail::vector2_methods_like<vec_methods_float>);
            static_assert(nkx::detail::vector2_methods_like<vec_methods_int>);
            static_assert(!nkx::detail::vector2_members_like<vec_methods_float>);
            // Accessors must be callable on a const object
            static_assert(!nkx::detail::vector2_methods_like<vec_non_const_methods>);
            static_assert(!nkx::detail::vector2_like<vec_non_const_methods>);
        }

        SUBCASE("vector2_like accepts both forms and cv/ref-qualified types") {
            static_assert(nkx::detail::vector2_like<vec_float>);
            static_assert(nkx::detail::vector2_like<vec_methods_float>);
            static_assert(nkx::detail::vector2_like<const vec_float>);
            static_assert(nkx::detail::vector2_like<const vec_float&>);
        }

        SUBCASE("rejected types") {
            static_assert(!nkx::detail::vector2_like<int>);
            static_assert(!nkx::detail::vector2_like<float*>);
            static_assert(!nkx::detail::vector2_like<only_x>);
            static_assert(!nkx::detail::vector2_like<vec_string_members>);
            static_assert(!nkx::detail::vector2_like<size_wh>);
            static_assert(!nkx::detail::vector2_like<struct nk_color>);
            static_assert(!nkx::detail::vector2_like<std::string>);
        }
    }

    TEST_CASE("size and dimension concepts") {
        SUBCASE("extents concepts") {
            static_assert(nkx::detail::rect_extents_members_like<size_wh>);
            static_assert(nkx::detail::rect_extents_members_like<size_width_height>);
            static_assert(nkx::detail::rect_extents_methods_like<size_wh_methods>);
            static_assert(nkx::detail::rect_extents_methods_like<size_width_height_methods>);
            static_assert(!nkx::detail::rect_extents_like<only_w>);
            static_assert(!nkx::detail::rect_extents_like<vec_float>);
        }

        SUBCASE("size_like is extents without a position") {
            static_assert(nkx::detail::size_like<size_wh>);
            static_assert(nkx::detail::size_like<size_width_height>);
            static_assert(nkx::detail::size_like<size_wh_methods>);
            static_assert(nkx::detail::size_like<size_width_height_methods>);
            static_assert(nkx::detail::size_like<size_both>);

            static_assert(!nkx::detail::size_like<vec_float>);
            static_assert(!nkx::detail::size_like<rect_wh>);
            static_assert(!nkx::detail::size_like<struct nk_vec2>);
            static_assert(!nkx::detail::size_like<struct nk_rect>);
            static_assert(!nkx::detail::size_like<only_w>);
            static_assert(!nkx::detail::size_like<int>);
        }

        SUBCASE("dimension2_like accepts sizes and vectors") {
            static_assert(nkx::detail::dimension2_like<size_wh>);
            static_assert(nkx::detail::dimension2_like<size_width_height_methods>);
            static_assert(nkx::detail::dimension2_like<vec_float>);
            static_assert(nkx::detail::dimension2_like<vec_methods_int>);
            static_assert(nkx::detail::dimension2_like<struct nk_vec2>);
            static_assert(nkx::detail::dimension2_like<struct nk_vec2i>);
            static_assert(!nkx::detail::dimension2_like<only_w>);
            static_assert(!nkx::detail::dimension2_like<int>);
        }

        SUBCASE("rects are not dimensions (to_nk would yield nk_rect, not nk_vec2)") {
            static_assert(!nkx::detail::dimension2_like<rect_wh>);
            static_assert(!nkx::detail::dimension2_like<rect_mixed>);
            static_assert(!nkx::detail::dimension2_like<struct nk_rect>);
            static_assert(!nkx::detail::dimension2_like<struct nk_recti>);
            static_assert(!size_convertible<rect_wh>);
            static_assert(!size_convertible<struct nk_rect>);
            static_assert(size_convertible<size_wh>);
            static_assert(size_convertible<vec_float>);
        }
    }

    TEST_CASE("rect concepts") {
        static_assert(nkx::detail::rect_like<rect_wh>);
        static_assert(nkx::detail::rect_like<rect_width_height>);
        static_assert(nkx::detail::rect_like<rect_wh_methods>);
        static_assert(nkx::detail::rect_like<rect_width_height_methods>);
        static_assert(nkx::detail::rect_like<rect_mixed>);
        static_assert(nkx::detail::rect_like<rect_both>);
        static_assert(nkx::detail::rect_like<struct nk_rect>);
        static_assert(nkx::detail::rect_like<struct nk_recti>);

        // A rect is also a vector2 (its position); overloads rely on subsumption
        static_assert(nkx::detail::vector2_like<rect_wh>);
        static_assert(nkx::detail::vector2_like<struct nk_rect>);

        static_assert(!nkx::detail::rect_like<vec_float>);
        static_assert(!nkx::detail::rect_like<size_wh>);
        static_assert(!nkx::detail::rect_like<struct nk_vec2>);
        static_assert(!nkx::detail::rect_like<struct nk_color>);
    }

    // =========================================================================
    // Overload resolution & signatures
    // =========================================================================

    TEST_CASE("to_nk / to_nk_i pick the right overload and return type") {
        using nkx::detail::to_nk;
        using nkx::detail::to_nk_i;

        static_assert(std::is_same_v<decltype(to_nk(vec_float{})), struct nk_vec2>);
        static_assert(std::is_same_v<decltype(to_nk(vec_methods_int{})), struct nk_vec2>);
        static_assert(std::is_same_v<decltype(to_nk(size_wh{})), struct nk_vec2>);
        static_assert(std::is_same_v<decltype(to_nk(rect_wh{})), struct nk_rect>);
        static_assert(std::is_same_v<decltype(to_nk(rect_mixed{})), struct nk_rect>);

        static_assert(std::is_same_v<decltype(to_nk_i(vec_float{})), struct nk_vec2i>);
        static_assert(std::is_same_v<decltype(to_nk_i(size_width_height{})), struct nk_vec2i>);
        static_assert(std::is_same_v<decltype(to_nk_i(rect_wh{})), struct nk_recti>);

        static_assert(std::is_same_v<decltype(nkx::detail::to_nk_vec2(vec_int{})), struct nk_vec2>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk_vec2_i(vec_int{})), struct nk_vec2i>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk_rect(rect_wh{})), struct nk_rect>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk_rect_i(rect_wh{})), struct nk_recti>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk_size(size_wh{})), struct nk_vec2>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk_size(vec_float{})), struct nk_vec2>);
        static_assert(std::is_same_v<decltype(nkx::detail::to_nk_size_i(size_wh{})), struct nk_vec2i>);

        static_assert(noexcept(to_nk(vec_float{})));
        static_assert(noexcept(to_nk_i(vec_float{})));
        static_assert(noexcept(to_nk(size_wh{})));
        static_assert(noexcept(to_nk(rect_wh{})));
        static_assert(noexcept(to_nk_i(rect_wh{})));
    }

    // =========================================================================
    // Vector2 conversions
    // =========================================================================

    TEST_CASE("vector2 to_nk (float)") {
        SUBCASE("float members") {
            auto r = nkx::detail::to_nk(vec_float{1.5f, -2.5f});
            CHECK(r.x == doctest::Approx(1.5f));
            CHECK(r.y == doctest::Approx(-2.5f));
        }
        SUBCASE("double members narrow to float") {
            auto r = nkx::detail::to_nk(vec_double{3.14159, -2.71828});
            CHECK(r.x == doctest::Approx(3.14159f));
            CHECK(r.y == doctest::Approx(-2.71828f));
        }
        SUBCASE("integer members") {
            auto r = nkx::detail::to_nk(vec_int{10, -20});
            CHECK(r.x == doctest::Approx(10.0f));
            CHECK(r.y == doctest::Approx(-20.0f));

            auto rs = nkx::detail::to_nk(vec_short{std::numeric_limits<short>::min(), std::numeric_limits<short>::max()});
            CHECK(rs.x == doctest::Approx(-32768.0f));
            CHECK(rs.y == doctest::Approx(32767.0f));

            auto ru = nkx::detail::to_nk(vec_u8{0, 255});
            CHECK(ru.x == doctest::Approx(0.0f));
            CHECK(ru.y == doctest::Approx(255.0f));
        }
        SUBCASE("mixed member types") {
            auto r = nkx::detail::to_nk(vec_mixed{7, 0.25});
            CHECK(r.x == doctest::Approx(7.0f));
            CHECK(r.y == doctest::Approx(0.25f));
        }
        SUBCASE("accessor methods") {
            auto rf = nkx::detail::to_nk(vec_methods_float{10.5f, 20.5f});
            CHECK(rf.x == doctest::Approx(10.5f));
            CHECK(rf.y == doctest::Approx(20.5f));

            auto ri = nkx::detail::to_nk(vec_methods_int{-15, 30});
            CHECK(ri.x == doctest::Approx(-15.0f));
            CHECK(ri.y == doctest::Approx(30.0f));
        }
        SUBCASE("zero and large magnitudes") {
            auto z = nkx::detail::to_nk(vec_float{0.0f, -0.0f});
            CHECK(z.x == doctest::Approx(0.0f));
            CHECK(z.y == doctest::Approx(0.0f));

            auto big = nkx::detail::to_nk(vec_double{1.0e6, -1.0e6});
            CHECK(big.x == doctest::Approx(1.0e6f));
            CHECK(big.y == doctest::Approx(-1.0e6f));
        }
        SUBCASE("native nk_vec2 is returned unchanged") {
            struct nk_vec2 v{42.0f, -84.0f};
            auto r = nkx::detail::to_nk(v);
            CHECK(r.x == doctest::Approx(42.0f));
            CHECK(r.y == doctest::Approx(-84.0f));
        }
        SUBCASE("native nk_vec2i converts to float") {
            struct nk_vec2i v{7, -14};
            auto r = nkx::detail::to_nk(v);
            CHECK(r.x == doctest::Approx(7.0f));
            CHECK(r.y == doctest::Approx(-14.0f));
        }
        SUBCASE("const reference argument") {
            const vec_float v{3.0f, 4.0f};
            const vec_float& ref = v;
            auto r = nkx::detail::to_nk(ref);
            CHECK(r.x == doctest::Approx(3.0f));
            CHECK(r.y == doctest::Approx(4.0f));
        }
    }

    TEST_CASE("vector2 to_nk_i (short)") {
        SUBCASE("integer members") {
            auto r = nkx::detail::to_nk_i(vec_int{10, -20});
            CHECK(r.x == 10);
            CHECK(r.y == -20);
        }
        SUBCASE("short limits survive") {
            auto r = nkx::detail::to_nk_i(vec_int{std::numeric_limits<short>::min(), std::numeric_limits<short>::max()});
            CHECK(r.x == std::numeric_limits<short>::min());
            CHECK(r.y == std::numeric_limits<short>::max());
        }
        SUBCASE("floating point truncates toward zero") {
            auto r = nkx::detail::to_nk_i(vec_float{1.9f, -1.9f});
            CHECK(r.x == 1);
            CHECK(r.y == -1);

            auto rd = nkx::detail::to_nk_i(vec_double{0.999, -0.999});
            CHECK(rd.x == 0);
            CHECK(rd.y == 0);
        }
        SUBCASE("accessor methods") {
            auto r = nkx::detail::to_nk_i(vec_methods_int{-15, 30});
            CHECK(r.x == -15);
            CHECK(r.y == 30);

            auto rf = nkx::detail::to_nk_i(vec_methods_float{2.5f, 3.5f});
            CHECK(rf.x == 2);
            CHECK(rf.y == 3);
        }
        SUBCASE("native nk_vec2i is returned unchanged") {
            struct nk_vec2i v{7, -14};
            auto r = nkx::detail::to_nk_i(v);
            CHECK(r.x == 7);
            CHECK(r.y == -14);
        }
        SUBCASE("native nk_vec2 converts to short") {
            struct nk_vec2 v{12.75f, -3.25f};
            auto r = nkx::detail::to_nk_i(v);
            CHECK(r.x == 12);
            CHECK(r.y == -3);
        }
    }

    TEST_CASE("vector2 named aliases match to_nk / to_nk_i") {
        const vec_double v{12.5, -7.25};
        auto a = nkx::detail::to_nk(v);
        auto b = nkx::detail::to_nk_vec2(v);
        CHECK(a.x == doctest::Approx(b.x));
        CHECK(a.y == doctest::Approx(b.y));

        auto ai = nkx::detail::to_nk_i(v);
        auto bi = nkx::detail::to_nk_vec2_i(v);
        CHECK(ai.x == bi.x);
        CHECK(ai.y == bi.y);
    }

    TEST_CASE("vector2 conversions are constexpr") {
        constexpr auto m = nkx::detail::to_nk(vec_float{5.0f, 6.0f});
        static_assert(m.x == 5.0f && m.y == 6.0f);

        constexpr auto f = nkx::detail::to_nk(vec_methods_int{-1, 2});
        static_assert(f.x == -1.0f && f.y == 2.0f);

        constexpr auto i = nkx::detail::to_nk_i(vec_double{9.9, -9.9});
        static_assert(i.x == 9 && i.y == -9);

        constexpr struct nk_vec2 native{1.0f, 2.0f};
        constexpr auto id = nkx::detail::to_nk(native);
        static_assert(id.x == 1.0f && id.y == 2.0f);
        CHECK(true);
    }

    // =========================================================================
    // Size conversions
    // =========================================================================

    TEST_CASE("size to_nk maps width->x, height->y") {
        SUBCASE("w/h members") {
            auto r = nkx::detail::to_nk(size_wh{800.0f, 600.0f});
            CHECK(r.x == doctest::Approx(800.0f));
            CHECK(r.y == doctest::Approx(600.0f));
        }
        SUBCASE("width/height members") {
            auto r = nkx::detail::to_nk(size_width_height{1024, 768});
            CHECK(r.x == doctest::Approx(1024.0f));
            CHECK(r.y == doctest::Approx(768.0f));
        }
        SUBCASE("w()/h() methods") {
            auto r = nkx::detail::to_nk(size_wh_methods{32, 64});
            CHECK(r.x == doctest::Approx(32.0f));
            CHECK(r.y == doctest::Approx(64.0f));
        }
        SUBCASE("width()/height() methods") {
            auto r = nkx::detail::to_nk(size_width_height_methods{1920.0, 1080.0});
            CHECK(r.x == doctest::Approx(1920.0f));
            CHECK(r.y == doctest::Approx(1080.0f));
        }
        SUBCASE("w/h takes precedence over width/height") {
            auto r = nkx::detail::to_nk(size_both{1.0f, 2.0f, 100.0f, 200.0f});
            CHECK(r.x == doctest::Approx(1.0f));
            CHECK(r.y == doctest::Approx(2.0f));
        }
    }

    TEST_CASE("size to_nk_i") {
        SUBCASE("each spelling") {
            auto a = nkx::detail::to_nk_i(size_wh{800.0f, 600.0f});
            CHECK(a.x == 800);
            CHECK(a.y == 600);

            auto b = nkx::detail::to_nk_i(size_width_height{1024, 768});
            CHECK(b.x == 1024);
            CHECK(b.y == 768);

            auto c = nkx::detail::to_nk_i(size_wh_methods{32, 64});
            CHECK(c.x == 32);
            CHECK(c.y == 64);

            auto d = nkx::detail::to_nk_i(size_width_height_methods{1920.0, 1080.0});
            CHECK(d.x == 1920);
            CHECK(d.y == 1080);
        }
        SUBCASE("fractional sizes truncate") {
            auto r = nkx::detail::to_nk_i(size_wh{99.99f, 0.5f});
            CHECK(r.x == 99);
            CHECK(r.y == 0);
        }
        SUBCASE("w/h takes precedence over width/height") {
            auto r = nkx::detail::to_nk_i(size_both{1.0f, 2.0f, 100.0f, 200.0f});
            CHECK(r.x == 1);
            CHECK(r.y == 2);
        }
    }

    TEST_CASE("to_nk_size / to_nk_size_i accept sizes and vectors") {
        auto s = nkx::detail::to_nk_size(size_width_height{300, 200});
        CHECK(s.x == doctest::Approx(300.0f));
        CHECK(s.y == doctest::Approx(200.0f));

        auto v = nkx::detail::to_nk_size(vec_float{50.0f, 60.0f});
        CHECK(v.x == doctest::Approx(50.0f));
        CHECK(v.y == doctest::Approx(60.0f));

        const struct nk_vec2 native{1.0f, 2.0f};
        auto n = nkx::detail::to_nk_size(native);
        CHECK(n.x == doctest::Approx(1.0f));
        CHECK(n.y == doctest::Approx(2.0f));

        auto si = nkx::detail::to_nk_size_i(size_wh{300.5f, 200.5f});
        CHECK(si.x == 300);
        CHECK(si.y == 200);

        auto vi = nkx::detail::to_nk_size_i(vec_methods_int{-5, 6});
        CHECK(vi.x == -5);
        CHECK(vi.y == 6);
    }

    TEST_CASE("size conversions are constexpr") {
        constexpr auto a = nkx::detail::to_nk(size_wh{100.0f, 200.0f});
        static_assert(a.x == 100.0f && a.y == 200.0f);

        constexpr auto b = nkx::detail::to_nk_i(size_width_height_methods{10.7, 20.2});
        static_assert(b.x == 10 && b.y == 20);

        constexpr auto c = nkx::detail::to_nk_size(size_wh_methods{3, 4});
        static_assert(c.x == 3.0f && c.y == 4.0f);
        CHECK(true);
    }

    // =========================================================================
    // Rect conversions
    // =========================================================================

    TEST_CASE("rect to_nk (float)") {
        SUBCASE("x/y/w/h members") {
            auto r = nkx::detail::to_nk(rect_wh{10.0f, 20.0f, 300.0f, 200.0f});
            CHECK(r.x == doctest::Approx(10.0f));
            CHECK(r.y == doctest::Approx(20.0f));
            CHECK(r.w == doctest::Approx(300.0f));
            CHECK(r.h == doctest::Approx(200.0f));
        }
        SUBCASE("x/y/width/height members") {
            auto r = nkx::detail::to_nk(rect_width_height{5, 15, 100, 50});
            CHECK(r.x == doctest::Approx(5.0f));
            CHECK(r.y == doctest::Approx(15.0f));
            CHECK(r.w == doctest::Approx(100.0f));
            CHECK(r.h == doctest::Approx(50.0f));
        }
        SUBCASE("x()/y()/w()/h() methods") {
            auto r = nkx::detail::to_nk(rect_wh_methods{1.0f, 2.0f, 30.0f, 40.0f});
            CHECK(r.x == doctest::Approx(1.0f));
            CHECK(r.y == doctest::Approx(2.0f));
            CHECK(r.w == doctest::Approx(30.0f));
            CHECK(r.h == doctest::Approx(40.0f));
        }
        SUBCASE("x()/y()/width()/height() methods") {
            auto r = nkx::detail::to_nk(rect_width_height_methods{-4, -8, 640, 480});
            CHECK(r.x == doctest::Approx(-4.0f));
            CHECK(r.y == doctest::Approx(-8.0f));
            CHECK(r.w == doctest::Approx(640.0f));
            CHECK(r.h == doctest::Approx(480.0f));
        }
        SUBCASE("position members with extent methods") {
            auto r = nkx::detail::to_nk(rect_mixed{3, 4, 50, 60});
            CHECK(r.x == doctest::Approx(3.0f));
            CHECK(r.y == doctest::Approx(4.0f));
            CHECK(r.w == doctest::Approx(50.0f));
            CHECK(r.h == doctest::Approx(60.0f));
        }
        SUBCASE("w/h takes precedence over width/height") {
            auto r = nkx::detail::to_nk(rect_both{0.0f, 0.0f, 1.0f, 2.0f, 100.0f, 200.0f});
            CHECK(r.w == doctest::Approx(1.0f));
            CHECK(r.h == doctest::Approx(2.0f));
        }
        SUBCASE("native nk_rect is returned unchanged") {
            struct nk_rect n{11.0f, 22.0f, 33.0f, 44.0f};
            auto r = nkx::detail::to_nk(n);
            CHECK(r.x == doctest::Approx(11.0f));
            CHECK(r.y == doctest::Approx(22.0f));
            CHECK(r.w == doctest::Approx(33.0f));
            CHECK(r.h == doctest::Approx(44.0f));
        }
        SUBCASE("native nk_recti converts to float") {
            struct nk_recti n{1, -2, 3, 4};
            auto r = nkx::detail::to_nk(n);
            CHECK(r.x == doctest::Approx(1.0f));
            CHECK(r.y == doctest::Approx(-2.0f));
            CHECK(r.w == doctest::Approx(3.0f));
            CHECK(r.h == doctest::Approx(4.0f));
        }
    }

    TEST_CASE("rect to_nk_i (short)") {
        SUBCASE("each spelling") {
            auto a = nkx::detail::to_nk_i(rect_wh{10.0f, 20.0f, 300.0f, 200.0f});
            CHECK(a.x == 10);
            CHECK(a.y == 20);
            CHECK(a.w == 300);
            CHECK(a.h == 200);

            auto b = nkx::detail::to_nk_i(rect_width_height{5, 15, 100, 50});
            CHECK(b.x == 5);
            CHECK(b.y == 15);
            CHECK(b.w == 100);
            CHECK(b.h == 50);

            auto c = nkx::detail::to_nk_i(rect_wh_methods{1.0f, 2.0f, 30.0f, 40.0f});
            CHECK(c.x == 1);
            CHECK(c.y == 2);
            CHECK(c.w == 30);
            CHECK(c.h == 40);

            auto d = nkx::detail::to_nk_i(rect_width_height_methods{-4, -8, 640, 480});
            CHECK(d.x == -4);
            CHECK(d.y == -8);
            CHECK(d.w == 640);
            CHECK(d.h == 480);

            auto e = nkx::detail::to_nk_i(rect_mixed{3, 4, 50, 60});
            CHECK(e.x == 3);
            CHECK(e.y == 4);
            CHECK(e.w == 50);
            CHECK(e.h == 60);
        }
        SUBCASE("fractional coordinates truncate toward zero") {
            auto r = nkx::detail::to_nk_i(rect_wh{-1.5f, 2.9f, 10.1f, 0.9f});
            CHECK(r.x == -1);
            CHECK(r.y == 2);
            CHECK(r.w == 10);
            CHECK(r.h == 0);
        }
        SUBCASE("w/h takes precedence over width/height") {
            auto r = nkx::detail::to_nk_i(rect_both{0.0f, 0.0f, 1.0f, 2.0f, 100.0f, 200.0f});
            CHECK(r.w == 1);
            CHECK(r.h == 2);
        }
        SUBCASE("native nk_recti is returned unchanged") {
            struct nk_recti n{1, 2, 3, 4};
            auto r = nkx::detail::to_nk_i(n);
            CHECK(r.x == 1);
            CHECK(r.y == 2);
            CHECK(r.w == 3);
            CHECK(r.h == 4);
        }
        SUBCASE("native nk_rect converts to short") {
            struct nk_rect n{1.5f, 2.5f, 3.5f, 4.5f};
            auto r = nkx::detail::to_nk_i(n);
            CHECK(r.x == 1);
            CHECK(r.y == 2);
            CHECK(r.w == 3);
            CHECK(r.h == 4);
        }
    }

    TEST_CASE("rect named aliases match to_nk / to_nk_i") {
        const rect_width_height_methods r{1, 2, 3, 4};
        auto a = nkx::detail::to_nk(r);
        auto b = nkx::detail::to_nk_rect(r);
        CHECK(a.x == doctest::Approx(b.x));
        CHECK(a.y == doctest::Approx(b.y));
        CHECK(a.w == doctest::Approx(b.w));
        CHECK(a.h == doctest::Approx(b.h));

        auto ai = nkx::detail::to_nk_i(r);
        auto bi = nkx::detail::to_nk_rect_i(r);
        CHECK(ai.x == bi.x);
        CHECK(ai.y == bi.y);
        CHECK(ai.w == bi.w);
        CHECK(ai.h == bi.h);
    }

    TEST_CASE("rect conversions are constexpr") {
        constexpr auto a = nkx::detail::to_nk(rect_wh{1.0f, 2.0f, 3.0f, 4.0f});
        static_assert(a.x == 1.0f && a.y == 2.0f && a.w == 3.0f && a.h == 4.0f);

        constexpr auto b = nkx::detail::to_nk(rect_mixed{1, 2, 3, 4});
        static_assert(b.x == 1.0f && b.y == 2.0f && b.w == 3.0f && b.h == 4.0f);

        constexpr auto c = nkx::detail::to_nk_i(rect_wh_methods{1.5f, 2.5f, 3.5f, 4.5f});
        static_assert(c.x == 1 && c.y == 2 && c.w == 3 && c.h == 4);

        constexpr struct nk_recti native{5, 6, 7, 8};
        constexpr auto d = nkx::detail::to_nk_i(native);
        static_assert(d.x == 5 && d.y == 6 && d.w == 7 && d.h == 8);
        CHECK(true);
    }

    // =========================================================================
    // Interop with Nuklear API
    // =========================================================================

    TEST_CASE("converted geometry is usable with Nuklear helpers") {
        auto r = nkx::detail::to_nk(rect_width_height{10, 20, 100, 50});
        auto pos = nk_rect_pos(r);
        auto size = nk_rect_size(r);
        CHECK(pos.x == doctest::Approx(10.0f));
        CHECK(pos.y == doctest::Approx(20.0f));
        CHECK(size.x == doctest::Approx(100.0f));
        CHECK(size.y == doctest::Approx(50.0f));

        auto native = nk_recta(nkx::detail::to_nk(vec_int{1, 2}), nkx::detail::to_nk(size_wh{3.0f, 4.0f}));
        CHECK(native.x == doctest::Approx(1.0f));
        CHECK(native.y == doctest::Approx(2.0f));
        CHECK(native.w == doctest::Approx(3.0f));
        CHECK(native.h == doctest::Approx(4.0f));
    }
}
