/**
 * @file widget.cc
 * @brief Layout / "Widget": every way to lay out a row, and free placement in a space
 */

#include "layout.hh"

namespace gallery::overview::layout {
    void widget_section(nkx::context_ref ctx) {
        auto caption = [&ctx](const char* text) {
            nkx_row(ctx, 30, 1) { nkx::label(ctx, text); }
        };
        auto three_buttons = [&ctx] {
            for (int i = 0; i < 3; ++i) {
                (void)nkx::button(ctx, "button");
            }
        };

        nkx_tree(ctx, nkx::tree_kind::node, "Widget") {
            caption("Dynamic fixed column layout with generated position and size:");
            nkx_row(ctx, 30, 3) { three_buttons(); }

            caption("static fixed column layout with generated position and size:");
            nkx_row(ctx, 30, 3, 100.0f) { three_buttons(); }

            caption("Dynamic array-based custom column layout with generated position and custom size:");
            nkx_row(ctx, 30, nkx::ratio(0.2f), nkx::ratio(0.6f), nkx::ratio(0.2f)) { three_buttons(); }

            caption("Static array-based custom column layout with generated position and custom size:");
            nkx_row(ctx, 30, nkx::px(100), nkx::px(200), nkx::px(50)) { three_buttons(); }

            caption("Dynamic immediate mode custom column layout with generated position and custom size:");
            nkx_row(ctx, 30, 3) {
                nkx_width(ctx, nkx::ratio(0.2f)) (void)nkx::button(ctx, "button");
                nkx_width(ctx, nkx::ratio(0.6f)) (void)nkx::button(ctx, "button");
                nkx_width(ctx, nkx::ratio(0.2f)) (void)nkx::button(ctx, "button");
            }

            caption("Static immediate mode custom column layout with generated position and custom size:");
            nkx_row(ctx, 30, 3, 100.0f) {
                (void)nkx::button(ctx, "button");
                nkx_width(ctx, nkx::px(200)) (void)nkx::button(ctx, "button");
                nkx_width(ctx, nkx::px(50)) (void)nkx::button(ctx, "button");
            }

            caption("Static free space with custom position and custom size:");
            nkx_space(ctx, 60) {
                nkx_at(ctx, nkx::rect(100, 0, 100, 30)) (void)nkx::button(ctx, "button");
                nkx_at(ctx, nkx::rect(0, 15, 100, 30)) (void)nkx::button(ctx, "button");
                nkx_at(ctx, nkx::rect(200, 15, 100, 30)) (void)nkx::button(ctx, "button");
                nkx_at(ctx, nkx::rect(100, 30, 100, 30)) (void)nkx::button(ctx, "button");
            }

            caption("Row template:");
            nkx_row(ctx, 30, nkx::fill, nkx::fill(80), nkx::px(80)) { three_buttons(); }
        }
    }
}
