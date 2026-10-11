/**
 * @file text.cc
 * @brief Widgets / "Text": aligned, colored and wrapped labels
 */

#include "widgets.hh"

#include <string_view>

namespace gallery::overview::widgets {
    void text_section(nkx::context_ref ctx) {
        nkx_tree(ctx, nkx::tree_kind::node, "Text") {
            nkx_grid(ctx, 20, 1) {
                nkx::label(ctx, "Label aligned left");
                nkx::label(ctx, {.align = nkx::align::center | nkx::align::middle}, "Label aligned centered");
                nkx::label(ctx, {.align = nkx::align::right}, "Label aligned right");
                nkx::label(ctx, {.color = nkx::color(0, 0, 255)}, "Blue text");
                nkx::label(ctx, {.color = nkx::color(255, 255, 0)}, "Yellow text");
                nkx::label(ctx, {.align = nkx::align::right}, std::string_view("Text without /0 terminator", 15));
            }
            nkx_row(ctx, 100, 1, 200.0f) {
                nkx::label_wrap(ctx, "This is a very long line to hopefully get this text to be wrapped into "
                                    "multiple lines to show line wrapping");
            }
            nkx_row(ctx, 100, 1) {
                nkx::label_wrap(ctx, "This is another long text to show dynamic window changes on multiline text");
            }
        }
    }
}
