/**
 * @file simple.cc
 * @brief Layout / "Simple": two scrolling groups side by side, one with a border
 */

#include "layout.hh"

#include "overview/common.hh"

namespace gallery::overview::layout {
    void simple_section(nkx::context_ref ctx) {
        nkx_tree(ctx, nkx::tree_kind::node, "Simple") {
            nkx_row(ctx, 300, 2) {
                nkx_group(ctx, "Group_Without_Border") {
                    nkx_grid(ctx, 18, 1, 150.0f) {
                        for (int i = 0; i < 64; ++i) {
                            nkx::label(ctx, failsafe::detail::hex(i, 2), ": scrollable region");
                        }
                    }
                }
                nkx_group(ctx, "Group_With_Border", nkx::group_flags::border) {
                    nkx_grid(ctx, 25, 2) {
                        for (int i = 0; i < 64; ++i) {
                            (void)nkx::button(ctx, zero_padded((((i % 7) * 10) ^ 32) + (64 + (i % 2) * 2), 8));
                        }
                    }
                }
            }
        }
    }
}
