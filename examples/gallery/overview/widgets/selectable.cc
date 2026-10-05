/**
 * @file selectable.cc
 * @brief Widgets / "Selectable": a list, and a grid where a click toggles the four neighbors
 */

#include "widgets.hh"

namespace gallery::overview::widgets {
    void selectable_section::draw(nkx::context_ref ctx) {
        nkx_tree(ctx, nkx::tree_kind::node, "Selectable") {
            nkx_tree(ctx, nkx::tree_kind::node, "List") {
                nkx_grid(ctx, 18, 1, 100.0f) {
                    nkx::selectable(ctx, list[0], "Selectable");
                    nkx::selectable(ctx, list[1], "Selectable");
                    nkx::label(ctx, "Not Selectable");
                    nkx::selectable(ctx, list[2], "Selectable");
                    nkx::selectable(ctx, list[3], "Selectable");
                }
            }
            nkx_tree(ctx, nkx::tree_kind::node, "Grid") {
                nkx_grid(ctx, 50, 4, 50.0f) {
                    for (std::size_t i = 0; i < grid.size(); ++i) {
                        if (nkx::selectable(ctx, {.align = nkx::align::center | nkx::align::middle}, grid[i], "Z")) {
                            const std::size_t x = i % 4;
                            const std::size_t y = i / 4;
                            if (x > 0) grid[i - 1] = !grid[i - 1];
                            if (x < 3) grid[i + 1] = !grid[i + 1];
                            if (y > 0) grid[i - 4] = !grid[i - 4];
                            if (y < 3) grid[i + 4] = !grid[i + 4];
                        }
                    }
                }
            }
        }
    }
}
