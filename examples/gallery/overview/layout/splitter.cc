/**
 * @file splitter.cc
 * @brief Layout / "Splitter": three tiles, resized with sliders or by dragging the space between them
 */

#include "layout.hh"

#include "overview/common.hh"

namespace gallery::overview::layout {
    namespace {
        /// True while the left mouse button is held over `bounds` (or was over it last frame, so a fast drag holds)
        bool dragging(nkx::context_ref ctx, struct nk_rect bounds) {
            const auto in = nkx::input(ctx);
            return (in.hovering(bounds) || in.was_hovering(bounds)) && in.mouse_down(nkx::mouse_button::left);
        }

        /// Moves `delta` from `shrink` to `grow`, keeping both at least 10 pixels
        void move_size(float& grow, float& shrink, float delta) {
            const float total = grow + shrink;
            grow = NK_CLAMP(10.0f, grow + delta, total - 10.0f);
            shrink = total - grow;
        }
    }

    void splitter_section::draw(nkx::context_ref ctx) {
        constexpr auto tile = nkx::group_flags::border | nkx::group_flags::no_scrollbar;

        nkx_tree(ctx, nkx::tree_kind::node, "Splitter") {
            const float dx = nkx::input(ctx).mouse_delta().x;
            const float dy = nkx::input(ctx).mouse_delta().y;
            nkx_grid(ctx, 20, 1, 320.0f) {
                nkx::label(ctx, "Use slider and spinner to change tile size");
                nkx::label(ctx, "Drag the space between tiles to change tile ratio");
            }

            nkx_tree(ctx, nkx::tree_kind::node, "Vertical") {
                float& a = vertical_a;
                float& b = vertical_b;
                float& c = vertical_c;
                nkx_grid(ctx, 30, 2, 100.0f) {
                    nkx::label(ctx, "left:");
                    nkx::slider(ctx, a, 10, 200, 10);
                    nkx::label(ctx, "middle:");
                    nkx::slider(ctx, b, 10, 200, 10);
                    nkx::label(ctx, "right:");
                    nkx::slider(ctx, c, 10, 200, 10);
                }

                nkx_row(ctx, 200, nkx::px(a), nkx::px(8), nkx::px(b), nkx::px(8), nkx::px(c)) {
                    nkx_group(ctx, "left", tile) { nkx_grid(ctx, 25, 1) { six_buttons(ctx); } }
                    if (dragging(ctx, nkx::next_widget_bounds(ctx))) {
                        move_size(a, b, dx);
                    }
                    nkx::spacing(ctx); // the scaler
                    nkx_group(ctx, "center", tile) { nkx_grid(ctx, 25, 1) { six_buttons(ctx); } }
                    if (dragging(ctx, nkx::next_widget_bounds(ctx))) {
                        move_size(b, c, dx);
                    }
                    nkx::spacing(ctx);
                    nkx_group(ctx, "right", tile) { nkx_grid(ctx, 25, 1) { six_buttons(ctx); } }
                }
            }

            nkx_tree(ctx, nkx::tree_kind::node, "Horizontal") {
                float& a = horizontal_a;
                float& b = horizontal_b;
                float& c = horizontal_c;
                nkx_grid(ctx, 30, 2, 100.0f) {
                    nkx::label(ctx, "top:");
                    nkx::slider(ctx, a, 10, 200, 10);
                    nkx::label(ctx, "middle:");
                    nkx::slider(ctx, b, 10, 200, 10);
                    nkx::label(ctx, "bottom:");
                    nkx::slider(ctx, c, 10, 200, 10);
                }

                nkx_row(ctx, a, 1) {
                    nkx_group(ctx, "top", tile) { nkx_grid(ctx, 25, 3) { six_buttons(ctx); } }
                }
                nkx_row(ctx, 8, 1) {
                    if (dragging(ctx, nkx::next_widget_bounds(ctx))) {
                        move_size(a, b, dy);
                    }
                    nkx::spacing(ctx);
                }
                nkx_row(ctx, b, 1) {
                    nkx_group(ctx, "middle", tile) { nkx_grid(ctx, 25, 3) { six_buttons(ctx); } }
                }
                nkx_row(ctx, 8, 1) {
                    if (dragging(ctx, nkx::next_widget_bounds(ctx))) {
                        move_size(b, c, dy);
                    }
                    nkx::spacing(ctx);
                }
                nkx_row(ctx, c, 1) {
                    nkx_group(ctx, "bottom", tile) { nkx_grid(ctx, 25, 3) { six_buttons(ctx); } }
                }
            }
        }
    }
}
