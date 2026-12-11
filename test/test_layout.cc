/**
 * @file test_layout.cc
 * @brief Unit tests for nkx::row, nkx::width, nkx::group, nkx::spacing, nkx::next_widget_bounds, nkx::min_row_height,
 *        nkx::space, nkx::at and their macros
 */

#include <doctest/doctest.h>
#include <nuklearpp/layout.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/window.hh>

#include "widget_frames.hh"

#include <limits>
#include <string>
#include <type_traits>
#include <vector>

namespace {
    nk_user_font make_font() {
        nk_user_font font{};
        font.height = 12.0f;
        font.width = [](nk_handle, float, const char*, int len) -> float {
            return static_cast<float>(len) * 8.0f;
        };
        return font;
    }

    // Headless context with one open window for the duration of the test
    struct test_window {
        nk_user_font font = make_font();
        nk_context ctx{};

        test_window() {
            nk_init_default(&ctx, &font);
            nk_input_begin(&ctx);
            nk_input_end(&ctx);
            nk_begin(&ctx, "Layout", nk_rect(0, 0, 408, 600), 0);
        }

        ~test_window() {
            nk_end(&ctx);
            nk_free(&ctx);
        }

        test_window(const test_window&) = delete;
        test_window& operator=(const test_window&) = delete;

        [[nodiscard]] nkx::context_ref ref() noexcept { return nkx::context_ref(&ctx); }

        // Places a placeholder widget and returns its bounds
        [[nodiscard]] struct nk_rect widget() {
            struct nk_rect bounds{};
            nk_widget(&bounds, &ctx);
            return bounds;
        }

        [[nodiscard]] std::vector<struct nk_rect> widgets(int count) {
            std::vector<struct nk_rect> result;
            for (int i = 0; i < count; ++i) {
                result.push_back(widget());
            }
            return result;
        }
    };

    void check_same(const std::vector<struct nk_rect>& actual, const std::vector<struct nk_rect>& expected) {
        REQUIRE(actual.size() == expected.size());
        for (std::size_t i = 0; i < actual.size(); ++i) {
            CAPTURE(i);
            CHECK(actual[i].w == doctest::Approx(expected[i].w).epsilon(0.01));
            CHECK(actual[i].h == doctest::Approx(expected[i].h));
        }
    }

    template<typename T>
    concept testable_as_rvalue = requires { static_cast<bool>(std::declval<T>()); };
}

TEST_SUITE("nuklearpp_layout") {

    // =========================================================================
    // Compile-time properties
    // =========================================================================

    TEST_CASE("row and width are neither copyable nor movable") {
        static_assert(!std::is_copy_constructible_v<nkx::row>);
        static_assert(!std::is_move_constructible_v<nkx::row>);
        static_assert(!std::is_copy_assignable_v<nkx::row>);
        static_assert(!std::is_copy_constructible_v<nkx::width>);
        static_assert(!std::is_move_constructible_v<nkx::width>);
        static_assert(!std::is_copy_assignable_v<nkx::width>);
        static_assert(!testable_as_rvalue<nkx::row>);
        CHECK(true);
    }

    // =========================================================================
    // nkx::row geometry
    // =========================================================================

    TEST_CASE("a list view is given no more rows than Nuklear's int height holds, spacing included (§19.5)") {
        test_window t;
        t.ctx.style.window.spacing.y = 4;
        const int rows = nkx::detail::list_view_rows(t.ref(), 20, 200'000'000);
        CHECK(rows > 0);
        CHECK(static_cast<long long>(rows) * (20 + 4) <= nkx::detail::list_view_max_height); // exact in a float
        CHECK(nkx::detail::list_view_rows(t.ref(), 20, 1000) == 1000); // a usual count is passed as is
    }

    TEST_CASE("a list view of 200 million rows opens, lays out its first rows and closes (§19.5)") {
        test_window t;
        t.ctx.style.window.spacing.y = 4;
        std::size_t first = 1, shown = 0;
        nk_layout_row_dynamic(&t.ctx, 200, 1);
        {
            nkx::list_view view(t.ref(), {.row_height = 20}, "huge", 200'000'000);
            REQUIRE(static_cast<bool>(view));
            first = view.first();
            shown = view.count();
            for (const std::size_t i : view) {
                (void)i;
                nkx::label(t.ref(), "row");
            }
        } // closed here: Nuklear's group end passes the total height through a float and back to an int
        CHECK(first == 0);
        CHECK(shown > 0);
    }

    TEST_CASE("dynamic row matches nk_layout_row_dynamic") {
        test_window t;
        nk_layout_row_dynamic(&t.ctx, 30, 3);
        const auto expected = t.widgets(3);

        std::vector<struct nk_rect> actual;
        {
            nkx::row row(t.ref(), 30, 3);
            actual = t.widgets(3);
        }
        check_same(actual, expected);
        CHECK(actual[0].y > expected[0].y); // its own line below the reference row
    }

    TEST_CASE("static row matches nk_layout_row_static") {
        test_window t;
        nk_layout_row_static(&t.ctx, 30, 80, 3);
        const auto expected = t.widgets(3);

        std::vector<struct nk_rect> actual;
        {
            nkx::row row(t.ref(), 30, 3, 80.0f);
            actual = t.widgets(3);
        }
        check_same(actual, expected);
        CHECK(actual[0].w == doctest::Approx(80.0f));
    }

    TEST_CASE("automatic height matches nk_layout_row_dynamic with height 0") {
        test_window t;
        nk_layout_row_dynamic(&t.ctx, 0, 2);
        const auto expected = t.widgets(2);

        std::vector<struct nk_rect> two_args;
        std::vector<struct nk_rect> zero_height;
        {
            nkx::row row(t.ref(), 2);
            two_args = t.widgets(2);
        }
        {
            nkx::row row(t.ref(), 0, 2);
            zero_height = t.widgets(2);
        }
        check_same(two_args, expected);
        check_same(zero_height, expected);
    }

    TEST_CASE("fractional heights are used as given") {
        test_window t;
        const float height = t.font.height * 1.5f;
        nkx::row row(t.ref(), height, 2);
        CHECK(t.widget().h == doctest::Approx(height));
    }

    TEST_CASE("the row really ends: a widget after it, without a new layout, gets zero width") {
        test_window t;
        {
            nkx::row row(t.ref(), 30, 2);
            (void)t.widgets(2);
        }
        CHECK(t.widget().w == doctest::Approx(0.0f));
    }

    // =========================================================================
    // nkx::width
    // =========================================================================

    TEST_CASE("width overrides the row width and restores it") {
        test_window t;
        nkx::row row(t.ref(), 30, 4);
        const auto before = t.widget();
        float inside = 0.0f;
        {
            nkx::width w(t.ref(), nkx::ratio(0.125f));
            inside = t.widget().w;
        }
        const auto after = t.widget();

        CHECK(inside == doctest::Approx(before.w / 2.0f).epsilon(0.05));
        CHECK(after.w == doctest::Approx(before.w));
    }

    TEST_CASE("width blocks nest") {
        test_window t;
        nkx::row row(t.ref(), 30, 3, 80.0f);
        float outer = 0.0f;
        float inner = 0.0f;
        float outer_again = 0.0f;
        {
            nkx::width o(t.ref(), nkx::px(120.0f));
            outer = t.widget().w;
            {
                nkx::width i(t.ref(), nkx::px(40.0f));
                inner = t.widget().w;
            }
            outer_again = t.widget().w;
        }
        CHECK(outer == doctest::Approx(120.0f));
        CHECK(inner == doctest::Approx(40.0f));
        CHECK(outer_again == doctest::Approx(120.0f));
    }

    TEST_CASE("fill takes the rest of a dynamic row") {
        test_window t;
        nkx::row row(t.ref(), 30, 2);
        float first = 0.0f;
        float rest = 0.0f;
        {
            nkx::width w(t.ref(), nkx::ratio(0.3f));
            first = t.widget().w;
        }
        {
            nkx::width w(t.ref(), nkx::fill);
            rest = t.widget().w;
        }
        CHECK(rest == doctest::Approx(first * 0.7f / 0.3f).epsilon(0.02));
    }

    TEST_CASE("a width within rounding of the remaining space still applies") {
        test_window t;
        // 10 columns of 0.1: after nine widgets `filled` is 0.900000095f, so 0.9 + 0.1 rounds to
        // 1.00000012f, and Nuklear alone would silently ignore a push of 0.1 for the last column
        nk_layout_row_begin(&t.ctx, NK_DYNAMIC, 30, 10);
        nk_layout_row_push(&t.ctx, 0.1f);
        const float tenth = t.widget().w;
        (void)t.widgets(8);
        REQUIRE(nkx::detail::current_panel(&t.ctx)->row.filled + 0.1f > 1.0f);

        nk_layout_row_push(&t.ctx, 0.05f); // a different active width, so an ignored push would show
        float last = 0.0f;
        {
            nkx::width w(t.ref(), nkx::ratio(0.1f));
            last = t.widget().w;
        }
        CHECK(last == doctest::Approx(tenth).epsilon(0.05)); // not the 0.05 that ignoring would leave
        nk_layout_row_end(&t.ctx);
    }

    // =========================================================================
    // Width units
    // =========================================================================

    TEST_CASE("width units") {
        static_assert(nkx::px(80).kind == nkx::column_width::unit::px);
        static_assert(nkx::px(80).value == 80.0f);
        static_assert(nkx::ratio(0.25f).kind == nkx::column_width::unit::ratio);
        static_assert(static_cast<nkx::column_width>(nkx::fill).kind == nkx::column_width::unit::fill);
        static_assert(static_cast<nkx::column_width>(nkx::fill).value == 0.0f);
        static_assert(nkx::fill(40).value == 40.0f);

        // a bare number is no longer a width: its meaning depended on the row
        static_assert(!std::is_constructible_v<nkx::width, nkx::context_ref, float>);
        static_assert(std::is_constructible_v<nkx::width, nkx::context_ref, nkx::column_width>);
        static_assert(std::is_constructible_v<nkx::width, nkx::context_ref, nkx::fill_width>);

        static_assert(std::is_constructible_v<nkx::row, nkx::context_ref, float, int>);
        static_assert(std::is_constructible_v<nkx::row, nkx::context_ref, float, nkx::column_width, nkx::fill_width>);
        static_assert(std::is_constructible_v<nkx::row, nkx::context_ref, nkx::column_width>);
        static_assert(!std::is_constructible_v<nkx::row, nkx::context_ref, float, int, nkx::column_width>);
        CHECK(true);
    }

    TEST_CASE("usable_row_width matches Nuklear's equal columns") {
        test_window t;
        nkx::row row(t.ref(), 30, 2);
        CHECK(t.widget().w == doctest::Approx(nkx::detail::usable_row_width(&t.ctx, 2) / 2.0f).epsilon(0.01));
        (void)t.widget();
    }

    TEST_CASE("px in a row with shared columns") {
        test_window t;
        nkx::row row(t.ref(), 30, 2);
        float w = 0.0f;
        {
            nkx::width w100(t.ref(), nkx::px(100));
            w = t.widget().w;
        }
        (void)t.widget();
        CHECK(w == doctest::Approx(100.0f).epsilon(0.01));
    }

    TEST_CASE("px wider than the rest of a row with shared columns takes the rest") {
        test_window t;
        nkx::row row(t.ref(), 30, 2);
        float first = 0.0f;
        float second = 0.0f;
        {
            nkx::width w(t.ref(), nkx::ratio(0.5f));
            first = t.widget().w;
        }
        {
            nkx::width w(t.ref(), nkx::px(10000));
            second = t.widget().w;
        }
        CHECK(second == doctest::Approx(first).epsilon(0.02));
    }

    TEST_CASE("ratio and fill in a row of fixed-width columns") {
        test_window t;
        const float usable = [&] {
            nkx::row probe(t.ref(), 30, 2, 80.0f);
            return nkx::detail::usable_row_width(&t.ctx, 2);
        }();
        float half = 0.0f;
        float rest = 0.0f;
        {
            nkx::row row(t.ref(), 30, 2, 80.0f);
            {
                nkx::width w(t.ref(), nkx::ratio(0.5f));
                half = t.widget().w;
            }
        }
        {
            nkx::row row(t.ref(), 30, 2, 80.0f);
            (void)t.widget();
            nkx::width w(t.ref(), nkx::fill);
            rest = t.widget().w;
        }
        CHECK(half == doctest::Approx(usable / 2.0f));
        CHECK(rest == doctest::Approx(usable - 80.0f));
    }

    // =========================================================================
    // Column lists
    // =========================================================================

    TEST_CASE("a column list matches Nuklear's template row") {
        test_window t;
        nk_layout_row_template_begin(&t.ctx, 30);
        nk_layout_row_template_push_static(&t.ctx, 80);
        nk_layout_row_template_push_dynamic(&t.ctx);
        nk_layout_row_template_push_static(&t.ctx, 50);
        nk_layout_row_template_end(&t.ctx);
        const auto expected = t.widgets(3);

        std::vector<struct nk_rect> actual;
        float usable = 0.0f;
        {
            nkx::row row(t.ref(), 30, nkx::px(80), nkx::fill, nkx::px(50));
            usable = nkx::detail::usable_row_width(&t.ctx, 3);
            actual = t.widgets(3);
        }
        check_same(actual, expected);
        CHECK(actual[0].w == doctest::Approx(80.0f));
        CHECK(actual[1].w == doctest::Approx(usable - 130.0f).epsilon(0.01));
        CHECK(actual[2].w == doctest::Approx(50.0f).epsilon(0.02));
    }

    TEST_CASE("fill columns share the rest equally") {
        test_window t;
        nkx::row row(t.ref(), 30, nkx::px(60), nkx::fill, nkx::fill);
        const auto w = t.widgets(3);
        CHECK(w[1].w == doctest::Approx(w[2].w).epsilon(0.01));
    }

    TEST_CASE("fill(min) follows Nuklear's variable columns") {
        test_window t;
        // the equal share of 408 - 80 is about 160: below the 300 minimum, so fill(300) gets exactly 300
        // and the plain fill gets what is left
        nk_layout_row_template_begin(&t.ctx, 30);
        nk_layout_row_template_push_static(&t.ctx, 80);
        nk_layout_row_template_push_dynamic(&t.ctx);
        nk_layout_row_template_push_variable(&t.ctx, 300);
        nk_layout_row_template_end(&t.ctx);
        const auto expected = t.widgets(3);

        std::vector<struct nk_rect> actual;
        {
            nkx::row row(t.ref(), 30, nkx::px(80), nkx::fill, nkx::fill(300));
            actual = t.widgets(3);
        }
        check_same(actual, expected);
        CHECK(actual[2].w == doctest::Approx(300.0f).epsilon(0.01));
        CHECK(actual[1].w < actual[2].w);
    }

    TEST_CASE("ratio columns are a fraction of the usable width") {
        test_window t;
        nkx::row row(t.ref(), 30, nkx::ratio(0.25f), nkx::fill);
        const float usable = nkx::detail::usable_row_width(&t.ctx, 2);
        const auto w = t.widgets(2);
        CHECK(w[0].w == doctest::Approx(usable * 0.25f).epsilon(0.01));
        CHECK(w[1].w == doctest::Approx(usable * 0.75f).epsilon(0.01));
    }

    TEST_CASE("a column list without a height uses the automatic height") {
        test_window t;
        float automatic = 0.0f;
        float listed = 0.0f;
        {
            nkx::row row(t.ref(), 2);
            automatic = t.widget().h;
            (void)t.widget();
        }
        {
            nkx::row row(t.ref(), nkx::px(80), nkx::fill);
            listed = t.widget().h;
            (void)t.widget();
        }
        CHECK(listed == doctest::Approx(automatic));
    }

    TEST_CASE("a column-list row really ends, and nkx::width doesn't apply in it") {
        test_window t;
        {
            nkx::row row(t.ref(), 30, nkx::px(80), nkx::fill);
            CHECK_FALSE(nkx::detail::in_builder_row(&t.ctx)); // nkx::width would trip its check
            (void)t.widgets(2);
        }
        CHECK(t.widget().w == doctest::Approx(0.0f));
    }

    TEST_CASE("row_overflowed detects a column-list row wrapping to a new line") {
        test_window t;
        nk_layout_row_template_begin(&t.ctx, 30);
        nk_layout_row_template_push_static(&t.ctx, 80);
        nk_layout_row_template_push_dynamic(&t.ctx);
        nk_layout_row_template_end(&t.ctx);
        const float start_y = nkx::detail::current_panel(&t.ctx)->at_y;
        (void)t.widgets(2);
        CHECK_FALSE(nkx::detail::row_overflowed(&t.ctx, start_y));
        (void)t.widget(); // templates repeat: a third widget starts a new line
        CHECK(nkx::detail::row_overflowed(&t.ctx, start_y));
    }

    TEST_CASE("nkx_row with a column list, and a group in a column") {
        test_window t;
        float label = 0.0f;
        float inner = 0.0f;
        nkx_row(t.ref(), 100, nkx::px(120), nkx::fill) {
            nkx_group(t.ref(), "column") {
                nkx_row(t.ref(), 20, 1) {
                    inner = t.widget().w;
                }
            }
            label = t.widget().w;
        }
        CHECK(inner > 0.0f);
        CHECK(inner < 120.0f);
        CHECK(label > 120.0f);
        CHECK(t.widget().w == doctest::Approx(0.0f)); // ended
    }

    // =========================================================================
    // nkx::grid
    // =========================================================================

    TEST_CASE("a grid with a column count wraps like nk_layout_row_dynamic") {
        test_window t;
        nk_layout_row_dynamic(&t.ctx, 30, 2);
        const auto expected = t.widgets(5);

        std::vector<struct nk_rect> actual;
        nkx_grid(t.ref(), 30, 2) {
            actual = t.widgets(5);
        }
        check_same(actual, expected);
        CHECK(actual[2].y > actual[0].y);              // the third widget starts a new line
        CHECK(actual[2].x == doctest::Approx(actual[0].x));
        CHECK(actual[4].y > actual[2].y);
        CHECK(t.widget().w == doctest::Approx(0.0f));   // ended
    }

    TEST_CASE("a grid with fixed widths wraps like nk_layout_row_static") {
        test_window t;
        nk_layout_row_static(&t.ctx, 50, 50, 4);
        const auto expected = t.widgets(16);

        std::vector<struct nk_rect> actual;
        nkx_grid(t.ref(), 50, 4, 50.0f) {
            actual = t.widgets(16);
        }
        check_same(actual, expected);
        CHECK(actual[0].w == doctest::Approx(50.0f));
        CHECK(actual[15].y > actual[11].y);
        CHECK(t.widget().w == doctest::Approx(0.0f));
    }

    TEST_CASE("a grid with a column list repeats its columns") {
        test_window t;
        std::vector<struct nk_rect> cells;
        nkx_grid(t.ref(), 25, nkx::px(120), nkx::fill) {
            CHECK_FALSE(nkx::detail::in_builder_row(&t.ctx)); // nkx::width doesn't apply
            cells = t.widgets(6);
        }
        CHECK(cells[0].w == doctest::Approx(120.0f));
        CHECK(cells[2].w == doctest::Approx(120.0f));
        CHECK(cells[2].y > cells[0].y);
        CHECK(cells[3].w == doctest::Approx(cells[1].w));
        CHECK(t.widget().w == doctest::Approx(0.0f));
    }

    TEST_CASE("a grid with automatic height matches nkx::row's") {
        test_window t;
        float row_height = 0.0f;
        float grid_height = 0.0f;
        nkx_row(t.ref(), 2) { row_height = t.widget().h; (void)t.widget(); }
        nkx_grid(t.ref(), 2) { grid_height = t.widget().h; }
        CHECK(grid_height == doctest::Approx(row_height));
    }

    // =========================================================================
    // nkx::spacing
    // =========================================================================

    TEST_CASE("spacing skips cells of a row") {
        test_window t;
        nk_layout_row_dynamic(&t.ctx, 30, 3);
        const auto expected = t.widgets(3);

        struct nk_rect first{};
        struct nk_rect last{};
        nkx_row(t.ref(), 30, 3) {
            first = t.widget();
            nkx::spacing(t.ref());
            last = t.widget();
        }
        CHECK(first.x == doctest::Approx(expected[0].x));
        CHECK(last.x == doctest::Approx(expected[2].x));

        struct nk_rect after_two{};
        nkx_row(t.ref(), 30, 3) {
            nkx::spacing(t.ref(), 2);
            after_two = t.widget();
        }
        CHECK(after_two.x == doctest::Approx(expected[2].x));
    }

    TEST_CASE("spacing takes a column of a column list") {
        test_window t;
        const float gap = t.ctx.style.window.spacing.x;
        struct nk_rect first{};
        struct nk_rect last{};
        nkx_row(t.ref(), 30, nkx::px(80), nkx::px(20), nkx::fill) {
            first = t.widget();
            nkx::spacing(t.ref());
            last = t.widget();
        }
        CHECK(last.x == doctest::Approx(first.x + 100.0f + 2.0f * gap).epsilon(0.01));
    }

    // =========================================================================
    // nkx::next_widget_bounds
    // =========================================================================

    TEST_CASE("next_widget_bounds equals the bounds the widget then gets") {
        test_window t;
        auto check_next = [&t](int count) {
            for (int i = 0; i < count; ++i) {
                CAPTURE(i);
                const struct nk_rect next = nkx::next_widget_bounds(t.ref());
                const struct nk_rect actual = t.widget();
                CHECK(next.x == actual.x);
                CHECK(next.y == actual.y);
                CHECK(next.w == actual.w);
                CHECK(next.h == actual.h);
            }
        };
        SUBCASE("shared columns") {
            nkx_row(t.ref(), 30, 3) { check_next(3); }
        }
        SUBCASE("fixed-width columns") {
            nkx_row(t.ref(), 30, 3, 80.0f) { check_next(3); }
        }
        SUBCASE("column list") {
            nkx_row(t.ref(), 30, nkx::px(80), nkx::fill, nkx::px(50)) { check_next(3); }
        }
        SUBCASE("inside nkx::width") {
            nkx_row(t.ref(), 30, 3) {
                nkx_width(t.ref(), nkx::ratio(0.5f)) check_next(1);
                nkx_width(t.ref(), nkx::fill) check_next(1);
            }
        }
    }

    // =========================================================================
    // nkx::min_row_height
    // =========================================================================

    TEST_CASE("min_row_height raises rows with automatic height, then restores the previous minimum") {
        test_window t;
        auto automatic_height = [&t] {
            float h = 0.0f;
            nkx_row(t.ref(), 1) { h = t.widget().h; }
            return h;
        };
        const float before = automatic_height();
        REQUIRE(before < 40.0f);

        float inside = 0.0f;
        float explicit_height = 0.0f;
        float column_list = 0.0f;
        float nested = 0.0f;
        float after_nested = 0.0f;
        float in_group = 0.0f;
        nkx_min_row_height(t.ref(), 40) {
            inside = automatic_height();
            nkx_row(t.ref(), 30, 1) { explicit_height = t.widget().h; }
            nkx_row(t.ref(), nkx::fill) { column_list = t.widget().h; }
            nkx_min_row_height(t.ref(), 60) {
                nested = automatic_height();
            }
            after_nested = automatic_height();
            nkx_row(t.ref(), 100, 1) {
                nkx_group(t.ref(), "group") {
                    in_group = automatic_height();
                }
            }
        }
        const float after = automatic_height();

        CHECK(inside == doctest::Approx(40.0f));
        CHECK(explicit_height == doctest::Approx(30.0f)); // explicit heights ignore the minimum
        CHECK(column_list == doctest::Approx(40.0f));
        CHECK(nested == doctest::Approx(60.0f));
        CHECK(after_nested == doctest::Approx(40.0f));    // the inner block restored 40, not the default
        CHECK(in_group == doctest::Approx(before));       // groups start with the default
        CHECK(after == doctest::Approx(before));
    }

    TEST_CASE("min_row_height is neither copyable nor movable") {
        static_assert(!std::is_copy_constructible_v<nkx::min_row_height>);
        static_assert(!std::is_move_constructible_v<nkx::min_row_height>);
        static_assert(!std::is_copy_assignable_v<nkx::min_row_height>);
        CHECK(true);
    }

    // =========================================================================
    // nkx::space and nkx::at
    // =========================================================================

    TEST_CASE("space and at: compile-time properties") {
        static_assert(!std::is_copy_constructible_v<nkx::space>);
        static_assert(!std::is_move_constructible_v<nkx::space>);
        static_assert(!std::is_copy_constructible_v<nkx::at>);
        static_assert(!std::is_move_constructible_v<nkx::at>);
        static_assert(std::is_constructible_v<nkx::at, nkx::context_ref, struct nk_rect>);
        static_assert(!std::is_constructible_v<nkx::at, nkx::context_ref, struct nk_vec2>);
        static_assert(!testable_as_rvalue<nkx::space>);
        CHECK(true);
    }

    TEST_CASE("nkx::at places a widget relative to the space's top-left corner") {
        test_window t;
        nkx_row(t.ref(), 50, 1) { (void)t.widget(); }

        nkx::space s(t.ref(), 200);
        const struct nk_rect b = s.bounds();
        struct nk_rect placed{};
        {
            nkx::at a(t.ref(), nk_rect(10, 20, 100, 30));
            placed = t.widget();
        }
        CHECK(b.y > 50.0f); // below the row, not the panel's top as nk_layout_space_bounds reports
        CHECK(b.h == doctest::Approx(200.0f));
        CHECK(b.w == doctest::Approx(nkx::detail::current_panel(&t.ctx)->bounds.w));
        CHECK(placed.x == doctest::Approx(b.x + 10.0f));
        CHECK(placed.y == doctest::Approx(b.y + 20.0f));
        CHECK(placed.w == doctest::Approx(100.0f));
        CHECK(placed.h == doctest::Approx(30.0f));
    }

    TEST_CASE("a widget placed without nkx::at gets zero size") {
        test_window t;
        struct nk_rect without{};
        struct nk_rect after_space{};
        {
            nkx::space s(t.ref(), 100);
            nkx_at(t.ref(), nk_rect(0, 0, 50, 20)) (void)t.widget();
            without = t.widget();
        }
        after_space = t.widget();
        CHECK(without.w == doctest::Approx(0.0f));
        CHECK(without.h == doctest::Approx(0.0f));
        CHECK(after_space.w == doctest::Approx(0.0f)); // the space really ends
    }

    TEST_CASE("a space has no widget limit, and the next row starts below its height") {
        test_window t;
        struct nk_rect b{};
        std::vector<struct nk_rect> placed;
        {
            nkx::space s(t.ref(), 120);
            b = s.bounds();
            for (int i = 0; i < 20; ++i) {
                nkx_at(t.ref(), nk_rect(static_cast<float>(i) * 10.0f, 5, 8, 8)) placed.push_back(t.widget());
            }
        }
        struct nk_rect after{};
        nkx_row(t.ref(), 30, 1) { after = t.widget(); }

        for (const auto& r : placed) {
            CHECK(r.y == doctest::Approx(b.y + 5.0f)); // no second space below the first
        }
        CHECK(after.y == doctest::Approx(b.y + 120.0f + t.ctx.style.window.spacing.y));
    }

    TEST_CASE("space coordinate conversions") {
        test_window t;
        nkx_row(t.ref(), 40, 1) { (void)t.widget(); }
        nkx::space s(t.ref(), 150);
        const struct nk_rect b = s.bounds();

        const struct nk_vec2 screen = s.to_screen(nk_vec2(15, 25));
        CHECK(screen.x == doctest::Approx(b.x + 15.0f));
        CHECK(screen.y == doctest::Approx(b.y + 25.0f));
        const struct nk_vec2 back = s.to_local(screen);
        CHECK(back.x == doctest::Approx(15.0f));
        CHECK(back.y == doctest::Approx(25.0f));

        // agrees with Nuklear's own converter
        const struct nk_vec2 nuklear = nk_layout_space_to_screen(&t.ctx, nk_vec2(15, 25));
        CHECK(screen.x == doctest::Approx(nuklear.x));
        CHECK(screen.y == doctest::Approx(nuklear.y));

        const struct nk_rect local = nk_rect(5, 6, 70, 20);
        struct nk_rect placed{};
        nkx_at(t.ref(), local) placed = t.widget();
        const struct nk_rect expected = s.to_screen(local);
        CHECK(placed.x == doctest::Approx(expected.x));
        CHECK(placed.y == doctest::Approx(expected.y));
        CHECK(placed.w == doctest::Approx(expected.w));
        const struct nk_rect round_trip = s.to_local(expected);
        CHECK(round_trip.x == doctest::Approx(local.x));
        CHECK(round_trip.y == doctest::Approx(local.y));
    }

    TEST_CASE("a group placed with nkx::at, and conversions inside it") {
        test_window t;
        nkx::space s(t.ref(), 200);
        const struct nk_vec2 outside = s.to_screen(nk_vec2(1, 2));
        struct nk_vec2 inside{};
        struct nk_rect inner{};
        bool in_space_inside_group = true;
        nkx_at(t.ref(), nk_rect(40, 30, 150, 120)) {
            nkx_group(t.ref(), "node", nkx::group_flags::border) {
                in_space_inside_group = nkx::detail::in_space(&t.ctx);
                inside = s.to_screen(nk_vec2(1, 2));
                nkx_row(t.ref(), 20, 1) { inner = t.widget(); }
            }
        }
        const struct nk_rect node = s.to_screen(nk_rect(40, 30, 150, 120));
        CHECK_FALSE(in_space_inside_group); // the group has its own layout
        CHECK(inside.x == doctest::Approx(outside.x));
        CHECK(inside.y == doctest::Approx(outside.y));
        CHECK(inner.x >= node.x);
        CHECK(inner.y >= node.y);
        CHECK(inner.x + inner.w <= node.x + node.w);
        CHECK(inner.y + inner.h <= node.y + node.h);
    }

    TEST_CASE("in_space") {
        test_window t;
        CHECK_FALSE(nkx::detail::in_space(&t.ctx));
        nkx_row(t.ref(), 30, 1) {
            CHECK_FALSE(nkx::detail::in_space(&t.ctx));
            (void)t.widget();
        }
        nkx_space(t.ref(), 50) {
            CHECK(nkx::detail::in_space(&t.ctx));
        }
        CHECK_FALSE(nkx::detail::in_space(&t.ctx)); // the space ended (Nuklear alone would still say "free space")
        CHECK(t.widget().w == doctest::Approx(0.0f));
    }

    // =========================================================================
    // Runtime check predicates
    // =========================================================================

    TEST_CASE("current_panel / in_builder_row") {
        nk_user_font font = make_font();
        nk_context ctx{};
        REQUIRE(nk_init_default(&ctx, &font));

        CHECK(nkx::detail::current_panel(nullptr) == nullptr);
        CHECK(nkx::detail::current_panel(&ctx) == nullptr); // no window open
        CHECK_FALSE(nkx::detail::in_builder_row(&ctx));

        nk_input_begin(&ctx);
        nk_input_end(&ctx);
        nk_begin(&ctx, "Predicates", nk_rect(0, 0, 200, 200), 0);
        CHECK(nkx::detail::current_panel(&ctx) != nullptr);
        CHECK_FALSE(nkx::detail::in_builder_row(&ctx)); // window, but no row

        nk_layout_row_dynamic(&ctx, 30, 2);
        CHECK_FALSE(nkx::detail::in_builder_row(&ctx)); // one-shot rows don't count
        {
            nkx::row row(nkx::context_ref(&ctx), 30, 2);
            CHECK(nkx::detail::in_builder_row(&ctx));
        }
        {
            nkx::row row(nkx::context_ref(&ctx), 30, 2, 50.0f);
            CHECK(nkx::detail::in_builder_row(&ctx));
        }

        nk_end(&ctx);
        nk_free(&ctx);
    }

    TEST_CASE("width_fits") {
        test_window t;
        nkx::row row(t.ref(), 30, 2);
        CHECK(nkx::detail::width_fits(&t.ctx, 0.7f));
        CHECK(nkx::detail::width_fits(&t.ctx, 1.0f));
        CHECK(nkx::detail::width_fits(&t.ctx, 0.0f));
        CHECK(nkx::detail::width_fits(&t.ctx, -1.0f));

        {
            nkx::width w(t.ref(), nkx::ratio(0.7f));
            (void)t.widget();
        }
        CHECK(nkx::detail::width_fits(&t.ctx, 0.3f));
        CHECK_FALSE(nkx::detail::width_fits(&t.ctx, 0.5f)); // 0.7 + 0.5 > 1
        CHECK(nkx::detail::width_fits(&t.ctx, 0.0f));       // "the rest" always fits
    }

    TEST_CASE("width_fits ignores static rows") {
        test_window t;
        nkx::row row(t.ref(), 30, 2, 80.0f);
        (void)t.widget();
        CHECK(nkx::detail::width_fits(&t.ctx, 10000.0f));
    }

    TEST_CASE("row_overflowed detects a static row wrapping to a new line") {
        test_window t;
        nk_layout_row_static(&t.ctx, 30, 80, 2); // same geometry as a 2-column static row
        const float start_y = nkx::detail::current_panel(&t.ctx)->at_y;
        (void)t.widgets(2);
        CHECK_FALSE(nkx::detail::row_overflowed(&t.ctx, start_y));
        (void)t.widget(); // third widget in a 2-column row: wraps
        CHECK(nkx::detail::row_overflowed(&t.ctx, start_y));
    }

    TEST_CASE("row_overflowed detects an overfilled dynamic row") {
        test_window t;
        nk_layout_row_begin(&t.ctx, NK_DYNAMIC, 30, 2);
        const float start_y = nkx::detail::current_panel(&t.ctx)->at_y;
        nk_layout_row_push(&t.ctx, 0.5f);
        (void)t.widgets(2);
        CHECK_FALSE(nkx::detail::row_overflowed(&t.ctx, start_y));
        (void)t.widget(); // three halves
        CHECK(nkx::detail::row_overflowed(&t.ctx, start_y));
        nk_layout_row_end(&t.ctx);
    }

    // =========================================================================
    // Macros
    // =========================================================================

    TEST_CASE("nkx_row block: runs once and ends at the closing brace") {
        test_window t;
        int runs = 0;
        nkx_row(t.ref(), 30, 2) {
            ++runs;
            CHECK(nkx::detail::in_builder_row(&t.ctx));
            (void)t.widgets(2);
        }
        CHECK(runs == 1);
        CHECK(t.widget().w == doctest::Approx(0.0f)); // ended
    }

    TEST_CASE("nkx_row and nkx_width with a single statement") {
        test_window t;
        float half = 0.0f;
        float quarter = 0.0f;
        nkx_row(t.ref(), 30, 3) {                          // 3 widgets: 1/2 + 1/4 + 1/4
            nkx_width(t.ref(), nkx::ratio(0.5f)) half = t.widget().w;
            nkx_width(t.ref(), nkx::ratio(0.25f)) quarter = t.widget().w;
            nkx_width(t.ref(), nkx::ratio(0.25f)) (void)t.widget();
        }
        CHECK(half == doctest::Approx(2.0f * quarter).epsilon(0.03));
    }

    TEST_CASE("nkx_width block restores the width at the closing brace") {
        test_window t;
        float before = 0.0f;
        float after = 0.0f;
        nkx_row(t.ref(), 30, 4) {
            before = t.widget().w;
            nkx_width(t.ref(), nkx::ratio(0.125f)) {
                (void)t.widget();
                (void)t.widget();
            }
            after = t.widget().w;
        }
        CHECK(after == doctest::Approx(before));
    }

    TEST_CASE("macros don't capture break / continue / return") {
        test_window t;
        int visited = 0;
        for (int i = 0; i < 5; ++i) {
            nkx_row(t.ref(), 30, 1) {
                (void)t.widget();
                ++visited;
                if (i == 1) {
                    break; // must leave the for loop, not just the row
                }
            }
        }
        CHECK(visited == 2);

        auto early = [&]() -> int {
            nkx_row(t.ref(), 30, 1) {
                nkx_width(t.ref(), nkx::ratio(0.5f)) {
                    (void)t.widget();
                    return 42;
                }
            }
            return 0;
        };
        CHECK(early() == 42);
        CHECK(t.widget().w == doctest::Approx(0.0f)); // the early return still ended the row
    }

    TEST_CASE("an else after nkx_row binds to the user's if") {
        test_window t;
        bool took_else = false;
        const bool show = false;
        if (show)
            nkx_row(t.ref(), 30, 1) {
                (void)t.widget();
            }
        else
            took_else = true;
        CHECK(took_else);
    }

    // =========================================================================
    // nkx::group
    // =========================================================================

    TEST_CASE("group constructors") {
        static_assert(!std::is_copy_constructible_v<nkx::group>);
        static_assert(!std::is_move_constructible_v<nkx::group>);
        // name and title may be different string types
        static_assert(std::is_constructible_v<nkx::group, nkx::context_ref, const char (&)[3], const char (&)[6]>);
        static_assert(std::is_constructible_v<nkx::group, nkx::context_ref, const char (&)[3], std::string&>);
        static_assert(std::is_constructible_v<nkx::group, nkx::context_ref, const char (&)[3], nkx::group_flags>);
        static_assert(std::is_constructible_v<nkx::group, nkx::context_ref, nk_scroll&, const char (&)[2]>);
        static_assert(std::is_constructible_v<nkx::group, nkx::context_ref, nk_scroll&>);
        // Nuklear keeps pointers to the scroll offsets until the group ends
        static_assert(!std::is_constructible_v<nkx::group, nkx::context_ref, nk_scroll&&, const char (&)[2]>);
        static_assert(!std::is_constructible_v<nkx::group, nkx::context_ref, nk_scroll&&>);
        static_assert(!testable_as_rvalue<nkx::group>);
    }

    TEST_CASE("rows nest through groups") {
        test_window t;
        float inner_width = 0.0f;
        struct nk_rect after{};
        nkx_row(t.ref(), 120, 2) {
            nkx_group(t.ref(), "group") {
                nkx_row(t.ref(), 20, 1) {
                    inner_width = t.widget().w;
                }
            }
            after = t.widget();
        }
        CHECK(inner_width > 0.0f);
        // the group ended: the parent row continues with its second cell
        CHECK(after.x > 150.0f);
        CHECK(after.w > 0.0f);
        CHECK(t.ctx.current->layout->parent == nullptr);
    }

    TEST_CASE("all group forms open and end") {
        test_window t;
        nk_scroll scroll{};
        const std::string title = "Title";
        int bodies = 0;
        nkx_row(t.ref(), 100, 4) {
            nkx_group(t.ref(), "plain", nkx::group_flags::border) { ++bodies; }
            nkx_group(t.ref(), "titled", title, nkx::group_flags::title) { ++bodies; }
            nkx_group(t.ref(), scroll, "Scrolled", nkx::group_flags::title) { ++bodies; }
            nkx_group(t.ref(), scroll) { ++bodies; }
        }
        CHECK(bodies == 4);
        CHECK(t.ctx.current->layout->parent == nullptr);
    }

    TEST_CASE("a clipped group skips its body but still takes its cell") {
        test_window t;
        nkx_row(t.ref(), 700, 1) {
            (void)t.widget();    // pushes the next row below the window
        }
        bool body_ran = false;
        struct nk_rect after{};
        nkx_row(t.ref(), 100, 2) {
            nkx_group(t.ref(), "hidden") {
                body_ran = true;
            }
            after = t.widget();
        }
        CHECK_FALSE(body_ran);
        CHECK(after.x > 150.0f);    // second cell: the group took the first one
    }

    TEST_CASE("a scrolled group starts at the caller's scroll position and keeps it") {
        // y of the group's first widget, with the group scrolled to `offset`
        auto first_widget_y = [](nk_uint offset) {
            test_window t;
            nk_scroll scroll{0, offset};
            float y = 0.0f;
            nkx_row(t.ref(), 100, 1) {
                nkx_group(t.ref(), scroll) {
                    for (int i = 0; i < 20; ++i) {
                        nkx_row(t.ref(), 20, 1) {
                            const float wy = t.widget().y;
                            if (i == 0) {
                                y = wy;
                            }
                        }
                    }
                }
            }
            CHECK(scroll.y == offset);
            return y;
        };
        CHECK(first_widget_y(0) - first_widget_y(40) == doctest::Approx(40.0f));
    }

    TEST_CASE("nkx_group body is skipped as a block, and break / return pass through") {
        test_window t;
        int after_loop = 0;
        nkx_row(t.ref(), 100, 2) {    // groups for i = 0 and i = 1
            for (int i = 0; i < 3; ++i) {
                nkx_group(t.ref(), "loop") {
                    if (i == 1) {
                        break;
                    }
                }
                ++after_loop;
            }
        }
        CHECK(after_loop == 1);
        CHECK(t.ctx.current->layout->parent == nullptr);
    }

    // =========================================================================
    // Building blocks (docs/design/toolkit.md §22.1)
    // =========================================================================

    TEST_CASE("cell takes the next cell of the row as a widget would; disabled inside a disabled scope") {
        test_window t;
        nkx::cell_result a, b;
        nkx_row(t.ref(), 30, 2) {
            a = nkx::cell(t.ref());
            nk_widget_disable_begin(&t.ctx);
            b = nkx::cell(t.ref());
            CHECK(nkx::is_disabled(t.ref()));
            nk_widget_disable_end(&t.ctx);
        }
        CHECK_FALSE(nkx::is_disabled(t.ref()));
        CHECK(a.visible);
        CHECK_FALSE(a.disabled);
        CHECK(b.disabled);
        CHECK(b.visible); // a disabled cell is drawn
        CHECK(a.bounds.h == doctest::Approx(30));
        CHECK(b.bounds.x > a.bounds.x + a.bounds.w - 1); // the second column
        CHECK(b.bounds.w == doctest::Approx(a.bounds.w));
    }

    TEST_CASE("cell: a cell clipped away isn't visible") {
        test_window t;
        nkx_row(t.ref(), 2000, 1) { (void)t.widget(); } // past the window's bottom
        nkx_row(t.ref(), 30, 1) {
            CHECK_FALSE(nkx::cell(t.ref()).visible);
        }
    }

    TEST_CASE("is_disabled outside a window is false") {
        nk_user_font font = make_font();
        nk_context ctx{};
        REQUIRE(nk_init_default(&ctx, &font));
        CHECK_FALSE(nkx::is_disabled(nkx::context_ref(&ctx)));
        nk_free(&ctx);
    }

    TEST_CASE("place puts the widgets that follow at a rectangle of the space, without a scope") {
        test_window t;
        nkx::space s(t.ref(), 200);
        nkx::place(t.ref(), {10, 20, 100, 30});
        const struct nk_rect r = nkx::cell(t.ref()).bounds;
        const struct nk_rect expected = s.to_screen(nk_rect(10, 20, 100, 30));
        CHECK(r.x == doctest::Approx(expected.x));
        CHECK(r.y == doctest::Approx(expected.y));
        CHECK(r.w == doctest::Approx(100));
        CHECK(r.h == doctest::Approx(30));
    }

    TEST_CASE("reserve takes a full-width row; remaining_height is what is left, and reserving it fills the window") {
        test_window t;
        const float before = nkx::remaining_height(t.ref());
        const nkx::cell_result r = nkx::reserve(t.ref(), 50);
        CHECK(r.bounds.h == doctest::Approx(50));
        CHECK(r.bounds.w == doctest::Approx(nk_window_get_content_region(&t.ctx).w));
        const float after = nkx::remaining_height(t.ref());
        CHECK(after == doctest::Approx(before - 50 - t.ctx.style.window.spacing.y));
        const nkx::cell_result rest = nkx::reserve(t.ref(), after);
        CHECK(rest.visible);
        // As Nuklear measures the content (the next row's start, the padding): no overflow, so no scroll bar, and
        // nothing to spare
        const struct nk_panel* p = t.ctx.current->layout;
        const float content_end = p->at_y + p->row.height + t.ctx.style.window.padding.y;
        CHECK(content_end <= p->bounds.y + p->bounds.h + 0.5f);
        CHECK(content_end >= p->bounds.y + p->bounds.h - 1);
        CHECK(nkx::remaining_height(t.ref()) < 1);
    }

    TEST_CASE("is_disabled: a read-only window isn't disabled (Nuklear makes windows under the top one read-only)") {
        nk_user_font font = make_font();
        nk_context ctx{};
        REQUIRE(nk_init_default(&ctx, &font));
        nk_input_begin(&ctx);
        nk_input_end(&ctx);
        nk_begin(&ctx, "ReadOnly", nk_rect(0, 0, 200, 200), NK_WINDOW_ROM);
        nkx::cell_result c;
        nkx_row(nkx::context_ref(&ctx), 30, 1) { c = nkx::cell(nkx::context_ref(&ctx)); }
        CHECK((ctx.current->layout->flags & NK_WINDOW_ROM) != 0);
        CHECK_FALSE(nkx::is_disabled(nkx::context_ref(&ctx)));
        CHECK_FALSE(c.disabled);
        CHECK(c.visible);
        nk_end(&ctx);
        nk_free(&ctx);
    }

    TEST_CASE("place: the widgets that follow all go to its rectangle, until the next") {
        test_window t;
        nkx::space s(t.ref(), 200);
        nkx::place(t.ref(), {10, 20, 100, 30});
        const struct nk_rect first = nkx::cell(t.ref()).bounds;
        const struct nk_rect second = nkx::cell(t.ref()).bounds;
        CHECK(second.x == doctest::Approx(first.x));
        CHECK(second.y == doctest::Approx(first.y));
        nkx::place(t.ref(), {50, 60, 20, 10});
        const struct nk_rect third = nkx::cell(t.ref()).bounds;
        CHECK(third.x == doctest::Approx(s.to_screen(nk_rect(50, 60, 20, 10)).x));
        CHECK(third.w == doctest::Approx(20));
    }

    TEST_CASE("remaining_height in a group counts the group's padding, not the window's") {
        test_window t;
        t.ctx.style.window.group_padding = nk_vec2(4, 20); // unlike the window's
        nkx_row(t.ref(), 300, 1) {
            nkx_group(t.ref(), "g", nkx::group_flags::no_scrollbar) {
                const float rest = nkx::remaining_height(t.ref());
                nkx::reserve(t.ref(), rest);
                const struct nk_panel* p = t.ctx.current->layout;
                const float content_end = p->at_y + p->row.height + t.ctx.style.window.group_padding.y;
                CHECK(content_end <= p->bounds.y + p->bounds.h + 0.5f);
                CHECK(content_end >= p->bounds.y + p->bounds.h - 1);
            }
        }
    }

    TEST_CASE("content_region is the area the window being built lays out in; inside a group, the group's (§22.2)") {
        test_window t;
        const struct nk_rect w = nkx::content_region(t.ref());
        CHECK(w.w == doctest::Approx(nk_window_get_content_region(&t.ctx).w));
        nkx::cell_result row = nkx::reserve(t.ref(), 30);
        CHECK(row.bounds.x == doctest::Approx(w.x));
        CHECK(row.bounds.w == doctest::Approx(w.w));
        nkx_row(t.ref(), 200, 1) {
            nkx_group(t.ref(), "g", nkx::group_flags::no_scrollbar) {
                const struct nk_rect g = nkx::content_region(t.ref());
                const struct nk_rect nuklear = nk_window_get_content_region(&t.ctx); // the group's, as Nuklear has it
                CHECK(g.x == doctest::Approx(nuklear.x));
                CHECK(g.y == doctest::Approx(nuklear.y));
                CHECK(g.w == doctest::Approx(nuklear.w));
                CHECK(g.h == doctest::Approx(nuklear.h));
                CHECK(g.w < w.w);
                CHECK(g.y > w.y + 30);
            }
        }
    }

    TEST_CASE("next_widget_bounds is the widget's cell on a row's next line too, ratio and template rows included") {
        // (nk_widget_bounds keeps the full line's offset there: the width of the next line's first cell is a pixel
        // off where that offset has a fraction, as in a group a fraction of the window wide)
        int checked = 0;
        for (int groups = 2; groups <= 6; ++groups) {
            for (int kind = 0; kind < 5; ++kind) {
                CAPTURE(groups);
                CAPTURE(kind);
                test_window t;
                nk_layout_row_dynamic(&t.ctx, 200, groups);
                REQUIRE(nk_group_begin(&t.ctx, "Group", 0));
                const auto line = [&] {
                    (void) t.widgets(2);           // the first line, full
                    const nkx::rect peeked = nkx::next_widget_bounds(t.ref());
                    const struct nk_rect placed = t.widget();
                    CHECK(peeked.x == placed.x);
                    CHECK(peeked.y == placed.y);
                    CHECK(peeked.w == placed.w);
                    CHECK(peeked.h == placed.h);
                    ++checked;
                };
                if (kind == 0) {
                    nkx_grid(t.ref(), 30, nkx::px(40), nkx::fill) { line(); }
                } else if (kind == 1) {
                    nkx_grid(t.ref(), 30, nkx::ratio(0.6f), nkx::fill) { line(); }
                } else if (kind == 2) {
                    nkx_grid(t.ref(), 30, nkx::fill, nkx::fill) { line(); }
                } else if (kind == 3) {
                    static const float ratios[] = {0.7f, 0.3f};
                    nk_layout_row(&t.ctx, NK_DYNAMIC, 30, 2, ratios);
                    line();
                } else {
                    nk_layout_row_begin(&t.ctx, NK_DYNAMIC, 30, 1); // (one column: each widget a line of its own)
                    nk_layout_row_push(&t.ctx, 0.37f);
                    (void) t.widget();
                    nk_layout_row_push(&t.ctx, 0.37f);
                    line();
                    nk_layout_row_end(&t.ctx);
                }
                nk_group_end(&t.ctx);
            }
        }
        CHECK(checked == 25);
    }

    TEST_CASE("peek_cell is where Nuklear places a group in the next cell, unrounded, on a row's next line too") {
        int checked = 0;
        for (int groups = 2; groups <= 6; ++groups) {
            CAPTURE(groups);
            test_window t;
            nk_layout_row_dynamic(&t.ctx, 200, groups);
            REQUIRE(nk_group_begin(&t.ctx, "Group", 0));
            nkx_grid(t.ref(), 30, nkx::ratio(0.3f), nkx::fill) {
                (void) t.widgets(2);               // the first line, full
                const struct nk_rect peeked = nkx::detail::peek_cell(&t.ctx);
                const struct nk_rect placed = test_support::placed_group(&t.ctx);
                CHECK(peeked.x == placed.x);
                CHECK(peeked.y == placed.y);
                CHECK(peeked.w == placed.w);
                ++checked;
            }
            nk_group_end(&t.ctx);
        }
        CHECK(checked == 5);
    }

    TEST_CASE("group_header_height is a titled group's title bar, as Nuklear sizes it (§26.5)") {
        test_window t;
        float content_top = 0, group_top = 0;
        nkx_row(t.ref(), 200, 1) {
            group_top = nkx::next_widget_bounds(t.ref()).y;
            nkx_group(t.ref(), "Titled", nkx::group_flags::title | nkx::group_flags::no_scrollbar) {
                content_top = nkx::content_region(t.ref()).y;
            }
        }
        // The content region starts right below the header (the group's padding is the first row's)
        CHECK(content_top - group_top == doctest::Approx(nkx::group_header_height(t.ref())));
    }
}

TEST_SUITE("nuklearpp_layout") {
    TEST_CASE("a floating-point number isn't a column count (§28.7)") {
        static_assert(!std::is_constructible_v<nkx::row, nkx::context_ref, double>);
        static_assert(!std::is_constructible_v<nkx::row, nkx::context_ref, float>);
        static_assert(std::is_constructible_v<nkx::row, nkx::context_ref, int>);
        static_assert(std::is_constructible_v<nkx::row, nkx::context_ref, std::size_t>);
        static_assert(std::is_constructible_v<nkx::row, nkx::context_ref, float, int>);
        static_assert(!std::is_constructible_v<nkx::grid, nkx::context_ref, double>);
        static_assert(std::is_constructible_v<nkx::grid, nkx::context_ref, int>);
        CHECK(true);
    }
}
