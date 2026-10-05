/**
 * @file group.cc
 * @brief Layout / "Group": a group whose flags and size are edited above it
 */

#include "layout.hh"

namespace gallery::overview::layout {
    void group_section::draw(nkx::context_ref ctx) {
        nkx_tree(ctx, nkx::tree_kind::node, "Group") {
            nkx_row(ctx, 30, 3) {
                nkx::checkbox(ctx, titlebar, "Titlebar");
                nkx::checkbox(ctx, border, "Border");
                nkx::checkbox(ctx, no_scrollbar, "No Scrollbar");
            }

            nkx_row(ctx, 22, nkx::px(50), nkx::px(130), nkx::px(130)) {
                nkx::label(ctx, "size:");
                nkx::property(ctx, {.drag_speed = 1.0f}, "#Width:", width, 100, 500, 10);
                nkx::property(ctx, {.drag_speed = 1.0f}, "#Height:", height, 100, 500, 10);
            }

            nkx::flags<nkx::group_flags> flags;
            if (border) flags |= nkx::group_flags::border;
            if (no_scrollbar) flags |= nkx::group_flags::no_scrollbar;
            if (titlebar) flags |= nkx::group_flags::title;

            nkx_row(ctx, static_cast<float>(height), 2, static_cast<float>(width)) {
                nkx_group(ctx, "Group", flags) {
                    nkx_grid(ctx, 18, 1, 100.0f) {
                        for (bool& s : selected) {
                            nkx::selectable(ctx, {.align = nkx::align::center | nkx::align::middle}, s,
                                            s ? "Selected" : "Unselected");
                        }
                    }
                }
            }
        }
    }
}
