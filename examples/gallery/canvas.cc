/**
 * @file canvas.cc
 * @brief "Canvas": filled and stroked shapes, text, polygons and curves
 */

#include "canvas.hh"

#include <array>

namespace gallery {
    void canvas_window(nkx::context_ref ctx, bool& open) {
        // canvas.c's canvas_begin: no padding or spacing, so one widget fills the window, on a light background
        nkx::style_scope s;
        auto& window_style = nkx::style(ctx).window;
        s.set(window_style.spacing, {0, 0})
         .set(window_style.padding, {0, 0})
         .set(window_style.fixed_background, nk_rgb(250, 250, 250));

        constexpr auto flags = nkx::window_flags::border | nkx::window_flags::movable | nkx::window_flags::scalable |
                               nkx::window_flags::minimizable | nkx::window_flags::closable |
                               nkx::window_flags::title | nkx::window_flags::no_scrollbar;
        if (auto win = nkx::window(ctx, open, "Canvas", {440, 10, 500, 550}, flags)) {
            nkx_row(ctx, win.content_region().h, 1) {
                const auto widget = nkx::custom_widget(ctx);
                if (!widget.visible) {
                    return;
                }
                const nkx::canvas c = widget.canvas(); // coordinates from the widget's top-left corner
                constexpr float pi = 3.141592654f;

                c.fill_rect({15, 15, 210, 210}, nkx::color(247, 230, 154), {.rounding = 5});
                c.fill_rect({20, 20, 200, 200}, nkx::color(188, 174, 118), {.rounding = 5});
                c.text({30, 30, 150, 20}, nkx::color(0, 0, 0), "Text to draw");
                c.fill_rect({250, 20, 100, 100}, nkx::color(0, 0, 255));
                c.fill_circle({70, 300}, 50, nkx::color(255, 0, 0));
                c.fill_triangle({250, 250}, {350, 250}, {300, 350}, nkx::color(0, 255, 0));
                c.fill_arc({300, 420}, 50, 0, pi * 3.0f / 4.0f, nkx::color(255, 255, 0));

                const std::array<struct nk_vec2, 6> filled{{{200, 250}, {250, 350}, {225, 350},
                                                            {200, 300}, {175, 350}, {150, 350}}};
                c.fill_polygon(filled, nkx::color(0, 0, 0));
                const std::array<struct nk_vec2, 6> outlined{{{200, 370}, {250, 470}, {225, 470},
                                                              {200, 420}, {175, 470}, {150, 470}}};
                c.stroke_polygon(outlined, nkx::color(0, 0, 0), {.thickness = 4});
                const std::array<struct nk_vec2, 4> zigzag{{{250, 200}, {275, 220}, {325, 170}, {350, 200}}};
                c.polyline(zigzag, nkx::color(255, 128, 0), {.thickness = 2});

                c.line({15, 10}, {200, 10}, nkx::color(189, 45, 75), {.thickness = 2});
                c.stroke_rect({370, 20, 100, 100}, nkx::color(0, 0, 255), {.thickness = 3, .rounding = 10});
                c.curve({380, 200}, {405, 270}, {455, 120}, {480, 200},
                        nkx::color(0, 150, 220), {.thickness = 2});
                c.stroke_circle({70, 420}, 50, nkx::color(0, 255, 120), {.thickness = 5});
                c.stroke_triangle({370, 250}, {470, 250}, {420, 350}, nkx::color(255, 0, 143), {.thickness = 6});
                c.stroke_arc({420, 420}, 50, 0, pi * 3.0f / 4.0f, nkx::color(0, 255, 255), {.thickness = 5});
            }
        }
    }
}
