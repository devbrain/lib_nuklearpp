/**
 * @file widgets.cc
 * @brief The overview's "Widgets" tab: its sections, in overview.c's order
 */

#include "widgets.hh"

namespace gallery::overview::widgets {
    void tab::draw(nkx::context_ref ctx) {
        nkx_tree(ctx, nkx::tree_kind::tab, "Widgets") {
            text_section(ctx);
            button_section(ctx);
            basic.draw(ctx);
            inactive.draw(ctx);
            selectable.draw(ctx);
            combo.draw(ctx);
            input.draw(ctx);
            rule_section(ctx);
        }
    }
}
