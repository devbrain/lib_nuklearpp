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
        s.set(window_style.spacing, nk_vec2(0, 0))
         .set(window_style.padding, nk_vec2(0, 0))
         .set(window_style.fixed_background, nk_rgb(250, 250, 250));

        constexpr auto flags = nkx::window_flags::border | nkx::window_flags::movable | nkx::window_flags::scalable |
                               nkx::window_flags::minimizable | nkx::window_flags::closable |
                               nkx::window_flags::title | nkx::window_flags::no_scrollbar;
        if (auto win = nkx::window(ctx, open, "Canvas", nk_rect(440, 10, 500, 550), flags)) {
            nkx_row(ctx, win.content_region().h, 1) {
                const auto widget = nkx::custom_widget(ctx);
                if (!widget.visible) {
                    return;
                }
                const nkx::canvas c = widget.canvas(); // coordinates from the widget's top-left corner
                constexpr float pi = 3.141592654f;

                c.fill_rect(nk_rect(15, 15, 210, 210), nk_rgb(247, 230, 154), {.rounding = 5});
                c.fill_rect(nk_rect(20, 20, 200, 200), nk_rgb(188, 174, 118), {.rounding = 5});
                c.text(nk_rect(30, 30, 150, 20), nk_rgb(0, 0, 0), "Text to draw");
                c.fill_rect(nk_rect(250, 20, 100, 100), nk_rgb(0, 0, 255));
                c.fill_circle(nk_vec2(70, 300), 50, nk_rgb(255, 0, 0));
                c.fill_triangle(nk_vec2(250, 250), nk_vec2(350, 250), nk_vec2(300, 350), nk_rgb(0, 255, 0));
                c.fill_arc(nk_vec2(300, 420), 50, 0, pi * 3.0f / 4.0f, nk_rgb(255, 255, 0));

                const std::array<struct nk_vec2, 6> filled{{{200, 250}, {250, 350}, {225, 350},
                                                            {200, 300}, {175, 350}, {150, 350}}};
                c.fill_polygon(filled, nk_rgb(0, 0, 0));
                const std::array<struct nk_vec2, 6> outlined{{{200, 370}, {250, 470}, {225, 470},
                                                              {200, 420}, {175, 470}, {150, 470}}};
                c.stroke_polygon(outlined, nk_rgb(0, 0, 0), {.thickness = 4});
                const std::array<struct nk_vec2, 4> zigzag{{{250, 200}, {275, 220}, {325, 170}, {350, 200}}};
                c.polyline(zigzag, nk_rgb(255, 128, 0), {.thickness = 2});

                c.line(nk_vec2(15, 10), nk_vec2(200, 10), nk_rgb(189, 45, 75), {.thickness = 2});
                c.stroke_rect(nk_rect(370, 20, 100, 100), nk_rgb(0, 0, 255), {.thickness = 3, .rounding = 10});
                c.curve(nk_vec2(380, 200), nk_vec2(405, 270), nk_vec2(455, 120), nk_vec2(480, 200),
                        nk_rgb(0, 150, 220), {.thickness = 2});
                c.stroke_circle(nk_vec2(70, 420), 50, nk_rgb(0, 255, 120), {.thickness = 5});
                c.stroke_triangle(nk_vec2(370, 250), nk_vec2(470, 250), nk_vec2(420, 350), nk_rgb(255, 0, 143), {.thickness = 6});
                c.stroke_arc(nk_vec2(420, 420), 50, 0, pi * 3.0f / 4.0f, nk_rgb(0, 255, 255), {.thickness = 5});
            }
        }
    }
}
