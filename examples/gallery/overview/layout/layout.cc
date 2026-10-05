/**
 * @file layout.cc
 * @brief The overview's "Layout" tab: its sections, in overview.c's order
 */

#include "layout.hh"

namespace gallery::overview::layout {
    void tab::draw(nkx::context_ref ctx) {
        nkx_tree(ctx, nkx::tree_kind::tab, "Layout") {
            widget_section(ctx);
            group.draw(ctx);
            tree.draw(ctx);
            notebook.draw(ctx);
            simple_section(ctx);
            complex.draw(ctx);
            splitter.draw(ctx);
            list_view.draw(ctx);
        }
    }
}
