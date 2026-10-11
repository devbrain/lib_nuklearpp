/**
 * @file complex.cc
 * @brief Layout / "Complex": six groups placed in a space
 */

#include "layout.hh"

#include "overview/common.hh"

namespace gallery::overview::layout {
    void complex_section::draw(nkx::context_ref ctx) {
        auto selectables = [&ctx](auto& selected) {
            nkx_grid(ctx, 18, 1, 100.0f) {
                for (bool& s : selected) {
                    nkx::selectable(ctx, {.align = nkx::align::center | nkx::align::middle}, s,
                                    s ? "Selected" : "Unselected");
                }
            }
        };
        auto buttons = [&ctx] {
            nkx_grid(ctx, 25, 1) { six_buttons(ctx); }
        };
        constexpr auto border = nkx::group_flags::border;

        nkx_tree(ctx, nkx::tree_kind::node, "Complex") {
            nkx_space(ctx, 500) {
                nkx_at(ctx, nkx::rect(0, 0, 150, 500)) {
                    nkx_group(ctx, "Group_left", border) { selectables(left); }
                }
                nkx_at(ctx, nkx::rect(160, 0, 150, 240)) {
                    nkx_group(ctx, "Group_top", border) { buttons(); }
                }
                nkx_at(ctx, nkx::rect(160, 250, 150, 250)) {
                    nkx_group(ctx, "Group_buttom", border) { buttons(); }
                }
                nkx_at(ctx, nkx::rect(320, 0, 150, 150)) {
                    nkx_group(ctx, "Group_right_top", border) { selectables(top); }
                }
                nkx_at(ctx, nkx::rect(320, 160, 150, 150)) {
                    nkx_group(ctx, "Group_right_center", border) { selectables(center); }
                }
                nkx_at(ctx, nkx::rect(320, 320, 150, 150)) {
                    nkx_group(ctx, "Group_right_bottom", border) { selectables(bottom); }
                }
            }
        }
    }
}
