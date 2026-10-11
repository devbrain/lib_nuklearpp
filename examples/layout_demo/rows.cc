/**
 * @file rows.cc
 * @brief "Rows & widths": every way to size a row and its columns
 */

#include "windows.hh"

namespace layout_demo {
    void rows_window::draw(nkx::context_ref ctx, struct nk_color accent) {
        nkx_window(ctx, "Rows & widths", nkx::rect(10, 10, 430, 780), window_style) {
            heading(ctx, accent, "nkx_row(ctx, 25, 3): equal columns");
            nkx_row(ctx, 25, 3) {
                (void)nkx::button(ctx, "One");
                (void)nkx::button(ctx, "Two");
                (void)nkx::button(ctx, "Three");
            }

            heading(ctx, accent, "nkx_row(ctx, 2): automatic height");
            nkx_row(ctx, 2) {
                nkx::label(ctx, "left");
                nkx::label(ctx, {.align = nkx::align::right}, "right");
            }

            heading(ctx, accent, "nkx_row(ctx, 25, 3, 80.0f): 80 px columns");
            nkx_row(ctx, 25, 3, 80.0f) {
                (void)nkx::button(ctx, "A");
                (void)nkx::button(ctx, "B");
                (void)nkx::button(ctx, "C");
            }

            heading(ctx, accent, "nkx_width: px, ratio, fill");
            nkx_row(ctx, 25, 3) {
                nkx_width(ctx, nkx::px(80)) (void)nkx::button(ctx, "px(80)");
                nkx_width(ctx, nkx::ratio(0.25f)) (void)nkx::button(ctx, "ratio(.25)");
                nkx_width(ctx, nkx::fill) (void)nkx::button(ctx, "fill");
            }

            heading(ctx, accent, "Column list: px(70) | fill | px(50)");
            nkx_row(ctx, 25, nkx::px(70), nkx::fill, nkx::px(50)) {
                nkx::label(ctx, "Volume");
                nkx::slider(ctx, volume, 0, 100, 1);
                nkx::label(ctx, {.align = nkx::align::right}, nkx::fixed(volume, 0));
            }

            heading(ctx, accent, "ratio(.3) | ratio(.2) | fill");
            nkx_row(ctx, 25, nkx::ratio(0.3f), nkx::ratio(0.2f), nkx::fill) {
                (void)nkx::button(ctx, "30%");
                (void)nkx::button(ctx, "20%");
                (void)nkx::button(ctx, "rest");
            }

            heading(ctx, accent, "px(60) | fill | fill(150): resize the window");
            nkx_row(ctx, 25, nkx::px(60), nkx::fill, nkx::fill(150)) {
                (void)nkx::button(ctx, "60 px");
                (void)nkx::button(ctx, "fill");
                (void)nkx::button(ctx, "fill(150)");
            }
            nkx_row(ctx, 48, 1) {
                nkx::label_wrap(ctx, "Fill columns share the rest equally; when the share drops below 150, "
                                    "fill(150) keeps 150 and plain fill gets what is left.");
            }

            heading(ctx, accent, "nkx::spacing: right-aligned button, a 20 px gap");
            nkx_row(ctx, 25, nkx::fill, nkx::px(90)) {
                nkx::spacing(ctx);
                (void)nkx::button(ctx, "OK");
            }
            nkx_row(ctx, 25, 3) {
                (void)nkx::button(ctx, "Before");
                nkx_width(ctx, nkx::px(20)) nkx::spacing(ctx);
                nkx_width(ctx, nkx::fill) (void)nkx::button(ctx, "After the gap");
            }

            heading(ctx, accent, "nkx_min_row_height(ctx, 40): taller automatic rows");
            nkx_min_row_height(ctx, 40) {
                nkx_row(ctx, 2) {
                    (void)nkx::button(ctx, "40 px");
                    (void)nkx::button(ctx, "tall");
                }
                nkx_row(ctx, 25, 1) {
                    (void)nkx::button(ctx, "An explicit height ignores the minimum");
                }
            }

            heading(ctx, accent, "nkx::next_widget_bounds: outlined before drawing");
            nkx_row(ctx, 30, 1) {
                const struct nk_rect next = nkx::next_widget_bounds(ctx);
                nkx::canvas(ctx).stroke_rect(next, nkx::color(255, 200, 90), {.thickness = 1.5f, .rounding = 3.0f});
                nkx::label(ctx, {.align = nkx::align::center},
                          "x=", next.x, " y=", next.y, " w=", next.w, " h=", next.h);
            }
        }
    }
}
