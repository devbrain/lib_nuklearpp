/**
 * @file test_chart.cc
 * @brief Unit tests for nkx::chart, nkx::lines and nkx::columns
 */

#include <doctest/doctest.h>
#include <nuklearpp/chart.hh>

#include "widget_frames.hh"

#include <array>
#include <span>
#include <cmath>
#include <cstddef>
#include <vector>

using test_support::frames;
using test_support::no_input;

namespace {
    /// The drawing area of a chart in `bounds` (the cell minus the chart padding)
    struct nk_rect chart_area(const nk_context& ctx, struct nk_rect bounds) {
        const struct nk_vec2 p = ctx.style.chart.padding;
        return nk_rect(bounds.x + p.x, bounds.y + p.y, bounds.w - 2 * p.x, bounds.h - 2 * p.y);
    }

    /// The center of column `i` of `count` full-height columns
    struct nk_vec2 column_center(const nk_context& ctx, struct nk_rect bounds, int i, int count) {
        const struct nk_rect a = chart_area(ctx, bounds);
        const float w = (a.w - static_cast<float>(count - 1)) / static_cast<float>(count);
        return nk_vec2(a.x + static_cast<float>(i) * (w + 1) + w / 2, a.y + a.h / 2);
    }

    auto mouse_at(struct nk_vec2 p) {
        return [p](nk_context* c) { nk_input_motion(c, static_cast<int>(p.x), static_cast<int>(p.y)); };
    }

    std::vector<struct nk_rect> fills_of(nk_context& ctx, struct nk_color color) {
        std::vector<struct nk_rect> rects;
        const struct nk_command* cmd = nullptr;
        nk_foreach(cmd, &ctx) {
            if (cmd->type == NK_COMMAND_RECT_FILLED) {
                const auto* r = reinterpret_cast<const struct nk_command_rect_filled*>(cmd);
                if (r->color.r == color.r && r->color.g == color.g && r->color.b == color.b) {
                    rects.push_back(nk_rect(r->x, r->y, r->w, r->h));
                }
            }
        }
        return rects;
    }

    // Runs one frame and returns the column fills of `color` before the frame is cleared
    template<typename Body>
    std::vector<struct nk_rect> draw_fills(frames& f, struct nk_color color, Body&& body) {
        nk_input_begin(&f.ctx);
        nk_input_end(&f.ctx);
        if (nk_begin(&f.ctx, "Widgets", nk_rect(0, 0, 408, 600), 0)) {
            body(nkx::context_ref(&f.ctx));
        }
        nk_end(&f.ctx);
        auto rects = fills_of(f.ctx, color);
        nk_clear(&f.ctx);
        return rects;
    }

    constexpr std::array<float, 4> full{1.0f, 1.0f, 1.0f, 1.0f};
}

TEST_SUITE("nuklearpp_chart") {

    TEST_CASE("columns draw one bar per value in the series color, clamped to the cell") {
        frames f;
        const struct nk_color red = nk_rgb(200, 10, 10);
        nkx::chart_result r;
        const std::array<float, 4> values{0.5f, 1.0f, 3.0f, -2.0f}; // 3 and -2 are outside 0..1
        const auto bars = draw_fills(f, red, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 100, 1) {
                r = nkx::chart(ctx, nkx::columns(values, {.min = 0, .max = 1, .color = red, .highlight = red}));
            }
        });
        REQUIRE(bars.size() == 3); // -2 is clamped to 0: an empty bar, which Nuklear doesn't draw
        for (const auto& bar : bars) {
            CHECK(bar.y >= r.bounds.y);
            CHECK(bar.y + bar.h <= r.bounds.y + r.bounds.h + 0.5f);
        }
        CHECK(bars[1].h > bars[0].h);                         // 1.0 is taller than 0.5
        CHECK(bars[2].h == doctest::Approx(bars[1].h));       // 3 is clamped to the max, 1
    }

    TEST_CASE("the hovered column, and a click on it") {
        frames f;
        nkx::chart_result r;
        auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 100, 1) { r = nkx::chart(ctx, nkx::columns(full, {.min = 0, .max = 1})); }
        };
        f.run(no_input, body);
        const struct nk_vec2 c2 = column_center(f.ctx, r.bounds, 2, 4);

        f.run(mouse_at(c2), body);
        REQUIRE(r.hovered_point);
        CHECK(r.hovered_point->series == 0);
        CHECK(r.hovered_point->index == 2);
        CHECK(r.hovered_point->value == doctest::Approx(1.0f));
        CHECK_FALSE(r.clicked_point);

        f.run([&](nk_context* c) {
            nk_input_motion(c, static_cast<int>(c2.x), static_cast<int>(c2.y));
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(c2.x), static_cast<int>(c2.y), nk_true);
        }, body);
        const auto pressed = r;
        f.run([&](nk_context* c) {
            nk_input_button(c, NK_BUTTON_LEFT, static_cast<int>(c2.x), static_cast<int>(c2.y), nk_false);
        }, body);
        const auto released = r;
#ifdef NK_BUTTON_TRIGGER_ON_RELEASE
        CHECK_FALSE(pressed.clicked_point);
        REQUIRE(released.clicked_point);
        CHECK(released.clicked_point->index == 2);
        CHECK(static_cast<bool>(released));
#else
        REQUIRE(pressed.clicked_point);
        CHECK(pressed.clicked_point->index == 2);
        CHECK_FALSE(released.clicked_point);
#endif
    }

    TEST_CASE("a line point is hovered near it; a function series equals a range series") {
        frames f;
        nkx::chart_result from_range;
        nkx::chart_result from_function;
        const std::array<float, 4> values{0.0f, 0.5f, 1.0f, 0.25f};
        auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 100, 1) { from_range = nkx::chart(ctx, nkx::lines(values, {.min = 0, .max = 1})); }
            nkx_row(ctx, 100, 1) {
                from_function = nkx::chart(ctx, nkx::lines(4, [&values](std::size_t i) { return values[i]; },
                                                         {.min = 0, .max = 1}));
            }
        };
        f.run(no_input, body);
        // point 1: x at one step, y at half height
        const struct nk_rect a = chart_area(f.ctx, from_range.bounds);
        f.run(mouse_at(nk_vec2(a.x + a.w / 4, a.y + a.h / 2)), body);
        REQUIRE(from_range.hovered_point);
        CHECK(from_range.hovered_point->index == 1);
        CHECK(from_range.hovered_point->value == doctest::Approx(0.5f));
        CHECK_FALSE(from_function.hovered_point);

        const struct nk_rect b = chart_area(f.ctx, from_function.bounds);
        f.run(mouse_at(nk_vec2(b.x + b.w / 4, b.y + b.h / 2)), body);
        REQUIRE(from_function.hovered_point);
        CHECK(from_function.hovered_point->index == 1);
    }

    TEST_CASE("several series: the hover names its series") {
        frames f;
        nkx::chart_result r;
        auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 100, 1) {
                r = nkx::chart(ctx, nkx::lines(std::array{0.0f, 0.0f}, {.min = 0, .max = 1}),
                              nkx::columns(full, {.min = 0, .max = 1}));
            }
        };
        f.run(no_input, body);
        f.run(mouse_at(column_center(f.ctx, r.bounds, 3, 4)), body);
        REQUIRE(r.hovered_point);
        CHECK(r.hovered_point->series == 1);
        CHECK(r.hovered_point->index == 3);
    }

    TEST_CASE("the scale comes from the data; columns grow from 0, and a flat series still draws") {
        frames f;
        const struct nk_color green = nk_rgb(10, 200, 10);
        const std::vector<int> flat{2, 2, 2};
        const auto bars = draw_fills(f, green, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 100, 1) { nkx::chart(ctx, nkx::columns(flat, {.color = green, .highlight = green})); }
        });
        REQUIRE(bars.size() == 3);
        for (const auto& bar : bars) {
            CHECK(std::isfinite(bar.h));
            CHECK(bar.h == doctest::Approx(bars[0].h)); // all full height: the scale is 0..2
        }
    }

    TEST_CASE("markers is set for the chart only") {
        frames f;
        const nk_bool before = f.ctx.style.chart.show_markers;
        nk_bool during = before;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 100, 1) {
                nkx::chart(ctx, {.markers = !before}, nkx::lines(full));
                during = !before; // the override is restored by the time the call returns
            }
        });
        CHECK(f.ctx.style.chart.show_markers == before);
        CHECK(during != before);
    }

    TEST_CASE("a chart reports the mouse over it, as the other results do (§25.6)") {
        frames f;
        nkx::chart_result r;
        const std::array<float, 3> values{0.2f, 0.4f, 0.6f};
        const auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 100, 1) { r = nkx::chart(ctx, nkx::lines(values, {.min = 0, .max = 1})); }
        };
        f.run(test_support::no_input, body);
        const int x = static_cast<int>(r.bounds.x + 5), y = static_cast<int>(r.bounds.y + 5);
        f.run([=](nk_context* c) { nk_input_motion(c, x, y); }, body);
        CHECK(r.hovered);
        f.run([=](nk_context* c) { nk_input_motion(c, x, static_cast<int>(r.bounds.y + r.bounds.h + 30)); }, body);
        CHECK_FALSE(r.hovered);
    }

    TEST_CASE("a series keeps a temporary range: a container moved in outlives the expression (§31.13)") {
        const auto series = nkx::columns(std::vector<int>{1, 2, 3});
        const auto lines = nkx::lines(std::vector<float>{0.5f, 0.25f});
        CHECK(series.values.size() == 3);
        CHECK(series.values.at(2) == 3.0f);
        CHECK(lines.values.at(1) == 0.25f);
        static_assert(std::is_same_v<decltype(series.values.range), std::vector<int>>); // (a copy of its own)
        std::vector<int> named{4, 5};
        static_assert(std::is_same_v<decltype(nkx::columns(named).values.range), const std::vector<int>*>);
    }
}
