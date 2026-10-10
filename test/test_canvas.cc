/**
 * @file test_canvas.cc
 * @brief Unit tests for nkx::canvas, nkx::clip_scope and nkx::custom_widget
 */

#include <doctest/doctest.h>
#include <nuklearpp/canvas.hh>
#include <nuklearpp/input.hh>
#include <nuklearpp/layout.hh>
#include <nuklearpp/window.hh>
#include <nuklearpp/style.hh>

#include "widget_frames.hh"

#include <array>
#include <cstdint>
#include <functional>
#include <algorithm>
#include <tuple>
#include <string>
#include <utility>
#include <vector>

using test_support::frames;
using test_support::no_input;

namespace {
    /// Runs one frame and hands each draw command of the window to `inspect` before the frame is cleared
    template<typename Body>
    void draw(frames& f, Body&& body, const std::function<void(const struct nk_command*)>& inspect) {
        nk_input_begin(&f.ctx);
        nk_input_end(&f.ctx);
        if (nk_begin(&f.ctx, "Widgets", nk_rect(0, 0, 408, 600), 0)) {
            body(nkx::context_ref(&f.ctx));
        }
        nk_end(&f.ctx);
        const struct nk_command* cmd = nullptr;
        nk_foreach(cmd, &f.ctx) {
            inspect(cmd);
        }
        nk_clear(&f.ctx);
    }

    template<typename T>
    const T& as(const struct nk_command* cmd) {
        return *reinterpret_cast<const T*>(cmd);
    }

    bool same(struct nk_color a, struct nk_color b) {
        return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
    }

    const struct nk_color marker = nk_rgb(12, 34, 56);
}

TEST_SUITE("nuklearpp_canvas") {

    TEST_CASE("an origin makes coordinates relative") {
        frames f;
        int found = 0;
        draw(f, [](nkx::context_ref ctx) {
            nkx::canvas(ctx, nk_rect(100, 50, 10, 10)).fill_rect(nk_rect(5, 6, 40, 30), marker, {.rounding = 4});
            nkx::canvas(ctx).fill_rect(nk_rect(5, 6, 40, 30), marker);
        }, [&](const struct nk_command* cmd) {
            if (cmd->type == NK_COMMAND_RECT_FILLED && same(as<nk_command_rect_filled>(cmd).color, marker)) {
                const auto& r = as<nk_command_rect_filled>(cmd);
                if (found == 0) {
                    CHECK(r.x == 105);
                    CHECK(r.y == 56);
                    CHECK(r.rounding == 4);
                } else {
                    CHECK(r.x == 5);
                    CHECK(r.y == 6);
                }
                CHECK(r.w == 40);
                CHECK(r.h == 30);
                ++found;
            }
        });
        CHECK(found == 2);
    }

    TEST_CASE("outlines, circles and lines") {
        frames f;
        bool rect = false;
        bool circle = false;
        bool line = false;
        draw(f, [](nkx::context_ref ctx) {
            const nkx::canvas c(ctx, nk_vec2(10, 10));
            c.stroke_rect(nk_rect(0, 0, 50, 20), marker, {.thickness = 3, .rounding = 6});
            c.fill_circle(nk_vec2(100, 100), 25, marker);
            c.line(nk_vec2(0, 200), nk_vec2(80, 220), marker, {.thickness = 2});
        }, [&](const struct nk_command* cmd) {
            if (cmd->type == NK_COMMAND_RECT && same(as<nk_command_rect>(cmd).color, marker)) {
                const auto& r = as<nk_command_rect>(cmd);
                rect = r.x == 10 && r.w == 50 && r.line_thickness == 3 && r.rounding == 6;
            } else if (cmd->type == NK_COMMAND_CIRCLE_FILLED && same(as<nk_command_circle_filled>(cmd).color, marker)) {
                const auto& c = as<nk_command_circle_filled>(cmd);
                circle = c.x == 85 && c.y == 85 && c.w == 50 && c.h == 50; // center 110,110, radius 25
            } else if (cmd->type == NK_COMMAND_LINE && same(as<nk_command_line>(cmd).color, marker)) {
                const auto& l = as<nk_command_line>(cmd);
                line = l.begin.x == 10 && l.begin.y == 210 && l.end.x == 90 && l.end.y == 230 && l.line_thickness == 2;
            }
        });
        CHECK(rect);
        CHECK(circle);
        CHECK(line);
    }

    TEST_CASE("polylines and polygons take any range of points") {
        frames f;
        int polyline_points = 0;
        int polygon_points = 0;
        const std::vector<struct nk_vec2> zigzag{{0, 0}, {10, 10}, {20, 0}, {30, 10}};
        const std::array triangle{nk_vec2(50, 50), nk_vec2(80, 50), nk_vec2(65, 80)};
        draw(f, [&](nkx::context_ref ctx) {
            const nkx::canvas c(ctx, nk_vec2(5, 5));
            c.polyline(zigzag, marker, {.thickness = 2});
            c.fill_polygon(triangle, marker);
        }, [&](const struct nk_command* cmd) {
            if (cmd->type == NK_COMMAND_POLYLINE && same(as<nk_command_polyline>(cmd).color, marker)) {
                const auto& p = as<nk_command_polyline>(cmd);
                polyline_points = p.point_count;
                CHECK(p.points[0].x == 5);
                CHECK(p.points[3].x == 35);
            } else if (cmd->type == NK_COMMAND_POLYGON_FILLED && same(as<nk_command_polygon_filled>(cmd).color, marker)) {
                polygon_points = as<nk_command_polygon_filled>(cmd).point_count;
            }
        });
        CHECK(polyline_points == 4);
        CHECK(polygon_points == 3);
    }

    TEST_CASE("text is joined and drawn in the style's font") {
        frames f;
        std::string drawn;
        draw(f, [](nkx::context_ref ctx) {
            nkx::canvas(ctx).text(nk_rect(10, 10, 200, 20), marker, "Score: ", 42);
        }, [&](const struct nk_command* cmd) {
            if (cmd->type == NK_COMMAND_TEXT && same(as<nk_command_text>(cmd).foreground, marker)) {
                const auto& t = as<nk_command_text>(cmd);
                drawn.assign(t.string, static_cast<std::size_t>(t.length));
                CHECK(t.font == &f.font);
                CHECK(t.background.a == 0);
            }
        });
        CHECK(drawn == "Score: 42");
    }

    TEST_CASE("text aligned in its rectangle: centered and middle, right and bottom (§30.6)") {
        frames f;
        std::vector<struct nk_vec2> at;
        draw(f, [](nkx::context_ref ctx) {
            const nkx::canvas c(ctx);
            c.text(nk_rect(10, 10, 200, 20), marker, "ab");                                    // as Nuklear: top left
            c.text({.align = nkx::align::center | nkx::align::middle}, nk_rect(10, 10, 200, 20), marker, "ab");
            c.text({.align = nkx::align::right | nkx::align::bottom}, nk_rect(10, 10, 200, 20), marker, "ab");
        }, [&](const struct nk_command* cmd) {
            if (cmd->type == NK_COMMAND_TEXT && same(as<nk_command_text>(cmd).foreground, marker)) {
                const auto& t = as<nk_command_text>(cmd);
                at.push_back(nk_vec2(t.x, t.y));
            }
        });
        REQUIRE(at.size() == 3);
        // "ab": 16 pixels wide, 12 high (the test font)
        CHECK(at[1].x - at[0].x == doctest::Approx(92));
        CHECK(at[1].y - at[0].y == doctest::Approx(4));
        CHECK(at[2].x - at[0].x == doctest::Approx(184));
        CHECK(at[2].y - at[0].y == doctest::Approx(8));
    }

    TEST_CASE("text wider than its rectangle, aligned, starts at its left and is cut at its right (§30.6 review)") {
        frames f;
        std::vector<struct nk_rect> at;
        draw(f, [](nkx::context_ref ctx) {
            const nkx::canvas c(ctx);
            c.text(nk_rect(100, 50, 40, 20), marker, "abcdefghij"); // (80 pixels)
            c.text({.align = nkx::align::right}, nk_rect(100, 50, 40, 20), marker, "abcdefghij");
            c.text({.align = nkx::align::center | nkx::align::middle}, nk_rect(100, 50, 40, 6), marker, "abcdefghij");
        }, [&](const struct nk_command* cmd) {
            if (cmd->type == NK_COMMAND_TEXT && same(as<nk_command_text>(cmd).foreground, marker)) {
                const auto& t = as<nk_command_text>(cmd);
                at.push_back(nk_rect(t.x, t.y, t.w, t.h));
            }
        });
        REQUIRE(at.size() == 3);
        for (const struct nk_rect& r : at) {
            CHECK(r.x == doctest::Approx(at[0].x));      // its left, not 40 pixels before it
            CHECK(r.x + r.w <= at[0].x + 40 + 0.5f);     // cut inside it
        }
        CHECK(at[2].y == doctest::Approx(at[0].y));      // taller than it: from its top
    }

    TEST_CASE("a clip scope sets a scissor and restores the previous one; shapes outside the clip are skipped") {
        frames f;
        std::vector<struct nk_rect> scissors;
        int inside = 0;
        int outside = 0;
        draw(f, [](nkx::context_ref ctx) {
            const nkx::canvas c(ctx);
            const auto clip = c.clip(nk_rect(20, 20, 50, 50));
            c.fill_rect(nk_rect(30, 30, 10, 10), marker);
            c.fill_rect(nk_rect(300, 300, 10, 10), marker); // entirely outside the clip
        }, [&](const struct nk_command* cmd) {
            if (cmd->type == NK_COMMAND_SCISSOR) {
                const auto& s = as<nk_command_scissor>(cmd);
                scissors.push_back(nk_rect(s.x, s.y, s.w, s.h));
            } else if (cmd->type == NK_COMMAND_RECT_FILLED && same(as<nk_command_rect_filled>(cmd).color, marker)) {
                ++(as<nk_command_rect_filled>(cmd).x == 30 ? inside : outside);
            }
        });
        CHECK(inside == 1);
        CHECK(outside == 0);
        bool set = false;
        for (std::size_t i = 0; i + 1 < scissors.size(); ++i) {
            if (scissors[i].x == 20 && scissors[i].w == 50) {
                set = true;
                CHECK(scissors[i + 1].w > 50); // the panel's clip again
            }
        }
        CHECK(set);
    }

    // =========================================================================
    // nkx::custom_widget
    // =========================================================================

    TEST_CASE("a custom widget takes a cell, and its canvas starts at the cell") {
        frames f;
        nkx::custom_widget_result w;
        struct nk_rect after{};
        bool drawn_at_cell = false;
        draw(f, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 40, 2) {
                w = nkx::custom_widget(ctx);
                w.canvas().fill_rect(nk_rect(0, 0, 10, 10), marker);
                after = nkx::next_widget_bounds(ctx);
                (void)nkx::custom_widget(ctx);
            }
        }, [&](const struct nk_command* cmd) {
            if (cmd->type == NK_COMMAND_RECT_FILLED && same(as<nk_command_rect_filled>(cmd).color, marker)) {
                const auto& r = as<nk_command_rect_filled>(cmd);
                drawn_at_cell = r.x == static_cast<short>(w.bounds.x) && r.y == static_cast<short>(w.bounds.y);
            }
        });
        CHECK(w.visible);
        CHECK(after.x > w.bounds.x + w.bounds.w - 1);
        CHECK(drawn_at_cell);
    }

    TEST_CASE("custom widget: hover, click and drag") {
        frames f;
        nkx::custom_widget_result w;
        auto body = [&](nkx::context_ref ctx) { nkx_row(ctx, 40, 1, 100.0f) { w = nkx::custom_widget(ctx); } };
        f.run(no_input, body);
        const int x = static_cast<int>(w.bounds.x + 50);
        const int y = static_cast<int>(w.bounds.y + 20);

        f.run([=](nk_context* c) { nk_input_motion(c, x, y); }, body);
        CHECK(w.hovered);
        CHECK(w.entered);
        CHECK_FALSE(w.active);

        f.run([=](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true); }, body);
        CHECK(w.active);
        const bool fired_on_press = w.clicked;

        // dragging out of the cell keeps it active and reports the movement
        f.run([=](nk_context* c) { nk_input_motion(c, x + 200, y + 30); }, body);
        CHECK(w.active);
        CHECK_FALSE(w.hovered);
        CHECK(w.exited);
        CHECK(w.drag.x == doctest::Approx(200.0f));
        CHECK(w.drag.y == doctest::Approx(30.0f));

        f.run([=](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x + 200, y + 30, nk_false); }, body);
        CHECK_FALSE(w.active);
#ifdef NK_BUTTON_TRIGGER_ON_RELEASE
        CHECK_FALSE(fired_on_press);
        CHECK_FALSE(w.clicked); // released outside: no click
#else
        CHECK(fired_on_press);
#endif
    }

    TEST_CASE("custom widget: drag_moves keeps hold of a widget that follows the mouse") {
        auto run = [](bool drag_moves) {
            frames f;
            struct nk_vec2 offset{0, 0}; // the widget is placed at offset each frame, and moved by its drag
            nkx::custom_widget_result w;
            auto body = [&](nkx::context_ref ctx) {
                nkx_space(ctx, 400) {
                    nkx_at(ctx, nk_rect(offset.x, offset.y, 60, 20)) {
                        w = nkx::custom_widget(ctx, {.drag_moves = drag_moves});
                    }
                }
                offset.x += w.drag.x;
                offset.y += w.drag.y;
            };
            f.run(no_input, body);
            const int x = static_cast<int>(w.bounds.x + 10);
            const int y = static_cast<int>(w.bounds.y + 10);
            f.run([=](nk_context* c) { nk_input_motion(c, x, y); nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true); }, body);
            for (int step = 1; step <= 5; ++step) {
                f.run([=](nk_context* c) { nk_input_motion(c, x + 30 * step, y + 30 * step); }, body);
            }
            return std::pair{w.active, offset};
        };
        const auto [held, moved] = run(true);
        CHECK(held);
        CHECK(moved.x == doctest::Approx(150.0f));
        CHECK(moved.y == doctest::Approx(150.0f));

        const auto [lost, stopped] = run(false);
        CHECK_FALSE(lost);             // the press position was left behind: the drag dropped
        CHECK(stopped.y < 150.0f);
    }

    TEST_CASE("custom widget: moved_by keeps hold through a clamped drag") {
        // A 60x20 widget dragged right in 30 px steps, its x clamped to [0, 60]; then dragged back
        auto run = [](bool report) {
            frames f;
            float x_pos = 0;
            nkx::custom_widget_result w;
            auto body = [&](nkx::context_ref ctx) {
                nkx_space(ctx, 400) {
                    nkx_at(ctx, nk_rect(x_pos, 0, 60, 20)) {
                        w = nkx::custom_widget(ctx);
                        if (w.active) {
                            const float before = x_pos;
                            x_pos = std::clamp(x_pos + w.drag.x, 0.0f, 60.0f);
                            if (report) {
                                w.moved_by(nk_vec2(x_pos - before, 0));
                            }
                        }
                    }
                }
            };
            f.run(no_input, body);
            const int x = static_cast<int>(w.bounds.x + 50); // near the right end: a drift soon leaves the widget
            const int y = static_cast<int>(w.bounds.y + 10);
            f.run([=](nk_context* c) { nk_input_motion(c, x, y); nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true); }, body);
            int mouse = x;
            for (int step = 0; step < 4; ++step) { // 120 px right: the widget stops after 60
                mouse += 30;
                f.run([=](nk_context* c) { nk_input_motion(c, mouse, y); }, body);
            }
            const float at_edge = x_pos;
            for (int step = 0; step < 4; ++step) { // 120 px back
                mouse -= 30;
                f.run([=](nk_context* c) { nk_input_motion(c, mouse, y); }, body);
            }
            return std::tuple{at_edge, x_pos, w.active};
        };
        const auto [edge, back, held] = run(true);
        CHECK(edge == doctest::Approx(60.0f));
        CHECK(held);
        CHECK(back < 60.0f); // it followed the mouse back

        const auto [edge_lost, stuck, lost] = run(false);
        CHECK(edge_lost == doctest::Approx(60.0f));
        CHECK_FALSE(lost);
        CHECK(stuck == doctest::Approx(60.0f)); // the drag dropped at the edge
    }

    TEST_CASE("custom widget: a full click inside fires once") {
        frames f;
        nkx::custom_widget_result w;
        int clicks = 0;
        auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 40, 1, 100.0f) { w = nkx::custom_widget(ctx); }
            clicks += w.clicked ? 1 : 0;
        };
        f.run(no_input, body);
        const int x = static_cast<int>(w.bounds.x + 50);
        const int y = static_cast<int>(w.bounds.y + 20);
        f.run([=](nk_context* c) { nk_input_motion(c, x, y); nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true); }, body);
        f.run([=](nk_context* c) { nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_false); }, body);
        f.run(no_input, body);
        CHECK(clicks == 1);
    }

    TEST_CASE("custom widget: no input when disabled, not visible when clipped") {
        frames f;
        nkx::custom_widget_result disabled;
        nkx::custom_widget_result clipped;
        auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 40, 1, 100.0f) {
                nkx_disabled(ctx) { disabled = nkx::custom_widget(ctx); }
            }
            nkx_row(ctx, 700, 1) { nkx::spacing(ctx); }
            nkx_row(ctx, 40, 1) { clipped = nkx::custom_widget(ctx); }
        };
        f.run(no_input, body);
        const int x = static_cast<int>(disabled.bounds.x + 50);
        const int y = static_cast<int>(disabled.bounds.y + 20);
        f.run([=](nk_context* c) { nk_input_motion(c, x, y); nk_input_button(c, NK_BUTTON_LEFT, x, y, nk_true); }, body);
        CHECK(disabled.visible);
        CHECK_FALSE(disabled.hovered);
        CHECK_FALSE(disabled.active);
        CHECK_FALSE(clipped.visible);
    }

    TEST_CASE("braces wherever core takes geometry: the canvas, its origin, input and spaces (§23.1)") {
        struct pixel_rect {
            int x, y, w, h;
        };
        frames f;
        int found = 0;
        bool hovering = true;
        nkx::point screen{};
        draw(f, [&](nkx::context_ref ctx) {
            const nkx::canvas c(ctx, {100, 50}); // an origin as braces: a point
            c.fill_rect({15, 15, 210, 210}, marker); // the canvas doc's own example
            c.line({0, 0}, {10, 10}, marker);
            nkx::canvas(ctx, pixel_rect{1, 2, 3, 4}).fill_rect(pixel_rect{0, 0, 5, 5}, marker); // a rectangle's corner
            hovering = nkx::input(ctx).hovering({-100, -100, 1, 1});
            nkx_space(ctx, 40) {
                screen = nkx::current_space(ctx).to_screen({3, 4});
            }
        }, [&](const struct nk_command* cmd) {
            if (cmd->type == NK_COMMAND_RECT_FILLED && same(as<nk_command_rect_filled>(cmd).color, marker)) {
                const auto& r = as<nk_command_rect_filled>(cmd);
                if (found == 0) {
                    CHECK(r.x == 115);
                    CHECK(r.y == 65);
                    CHECK(r.w == 210);
                } else {
                    CHECK(r.x == 1);
                    CHECK(r.y == 2);
                    CHECK(r.w == 5);
                }
                ++found;
            }
        });
        CHECK(found == 2);
        CHECK_FALSE(hovering);
        CHECK(screen.x > 3);
    }

    TEST_CASE("custom widget: entered and exited test the visible part on both frames (§24.7)") {
        frames f;
        nkx::custom_widget_result w;
        struct nk_rect clip{};
        auto body = [&](nkx::context_ref ctx) {
            nkx_row(ctx, 100, 1) {
                nkx_group(ctx, "g", nkx::group_flags::no_scrollbar) {
                    clip = nkx::content_region(ctx);
                    nkx_row(ctx, 200, 1) { w = nkx::custom_widget(ctx); } // past the group's bottom
                }
            }
        };
        f.run(no_input, body);
        REQUIRE(w.bounds.y + w.bounds.h > clip.y + clip.h + 20);
        const int x = static_cast<int>(w.bounds.x + 10);
        const int hidden = static_cast<int>(clip.y + clip.h + 10); // in the cell, out of sight
        const int shown = static_cast<int>(clip.y + clip.h - 10);
        f.run([=](nk_context* c) { nk_input_motion(c, x, hidden); }, body);
        CHECK_FALSE(w.hovered);
        f.run([=](nk_context* c) { nk_input_motion(c, x, shown); }, body);
        CHECK(w.hovered);
        CHECK(w.entered); // from out of sight into view
        f.run([=](nk_context* c) { nk_input_motion(c, x, hidden); }, body);
        CHECK(w.exited);
        f.run([=](nk_context* c) { nk_input_motion(c, x, hidden + 5); }, body);
        CHECK_FALSE(w.exited); // moving out of sight isn't leaving again
    }

    TEST_CASE("an image's and a nine-slice's tint is any color type (§24.8)") {
        struct rgba {
            std::uint8_t r, g, b, a;
        };
        frames f;
        f.run(no_input, [&](nkx::context_ref ctx) {
            nkx_row(ctx, 40, 1) {
                const nkx::canvas c(ctx);
                c.image({0, 0, 10, 10}, nk_image_id(7), rgba{1, 2, 3, 255});
                c.image({0, 0, 10, 10}, nk_image_id(8)); // white by default
            }
        });
        REQUIRE(f.images.size() == 2);
        CHECK(f.images[0].tint.r == 1);
        CHECK(f.images[0].tint.b == 3);
        CHECK(f.images[1].tint.g == 255);
    }
}
