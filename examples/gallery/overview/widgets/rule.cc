/**
 * @file rule.cc
 * @brief Widgets / "Horizontal Rule"
 */

#include "widgets.hh"

namespace gallery::overview::widgets {
    void rule_section(nkx::context_ref ctx) {
        nkx_tree(ctx, nkx::tree_kind::node, "Horizontal Rule") {
            nkx_row(ctx, 12, 1) {
                nkx::label(ctx, "Use this to subdivide spaces visually");
            }
            nkx_row(ctx, 4, 1) {
                nkx::rule(ctx, {.color = nkx::color(255, 255, 255), .rounded = true});
            }
            nkx_row(ctx, 75, 1) {
                nkx::label_wrap(ctx, "Best used in 'Card'-like layouts, with a bigger title font on top. Takes on the "
                                    "size of the previous layout definition. Rounding optional.");
            }
        }
    }
}
