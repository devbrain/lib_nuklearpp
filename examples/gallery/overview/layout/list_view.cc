/**
 * @file list_view.cc
 * @brief Layout / "List View" (not in overview.c): nkx::list_view builds only the visible rows of 100,000
 */

#include "layout.hh"

namespace gallery::overview::layout {
    void list_view_section::draw(nkx::context_ref ctx) {
        nkx_tree(ctx, nkx::tree_kind::node, "List View") {
            constexpr std::size_t rows = 100000;
            const nkx::list_view_options options{.row_height = 18, .flags = nkx::group_flags::border};
            nkx_grid(ctx, 25, 3) {
                if (nkx::button(ctx, "Top")) nkx::scroll_list_view_to(ctx, "rows", 0, options.row_height);
                if (nkx::button(ctx, "Middle")) nkx::scroll_list_view_to(ctx, "rows", rows / 2, options.row_height);
                if (nkx::button(ctx, "End")) nkx::scroll_list_view_to(ctx, "rows", rows, options.row_height);
            }
            nkx_row(ctx, 200, 1) {
                nkx::list_view view(ctx, "rows", rows, options);
                for (std::size_t i : view) {
                    const auto row = nkx::selectable(ctx, selected, i, "Row ", i);
                    if (nkx::clicked(ctx, row, nkx::mouse_button::double_click)) {
                        status = "Opened row " + std::to_string(i);
                    } else if (nkx::clicked(ctx, row, nkx::mouse_button::right)) {
                        status = "Right-clicked row " + std::to_string(i);
                    }
                }
                shown = {view.first(), view.count()};
            }
            nkx_row(ctx, 20, 1) {
                nkx::label(ctx, "Built rows ", shown.first, "..", shown.first + shown.second, " of ", rows);
            }
            nkx_row(ctx, 20, 1) { nkx::label(ctx, status); }
        }
    }
}
