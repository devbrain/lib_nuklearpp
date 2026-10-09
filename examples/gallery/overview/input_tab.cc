/**
 * @file input_tab.cc
 * @brief The overview's "Input" tab: each mouse button's state, and the wheel
 */

#include "overview/tabs.hh"

namespace gallery::overview {
    void input_tab(nkx::context_ref ctx) {
        static constexpr std::array<const char*, nkx::mouse_button_count> button_names{
            "Left", "Middle", "Right", "Double Click", "X1", "X2"
        };
        const auto in = nkx::input(ctx);

        nkx_tree(ctx, nkx::tree_kind::tab, "Input") {
            nkx_row(ctx, 30, 1) { nkx::label(ctx, "Mouse Buttons"); }
            nkx_grid(ctx, 20, 2) {
                for (std::size_t i = 0; i < button_names.size(); ++i) {
                    const auto button = static_cast<nkx::mouse_button>(i);
                    nkx::label(ctx, button_names[i]);
                    if (in.mouse_pressed(button)) {
                        nkx::label(ctx, "Pressed");
                    } else if (in.mouse_down(button)) {
                        nkx::label(ctx, "Down");
                    } else if (in.mouse_released(button)) {
                        nkx::label(ctx, "Released");
                    } else {
                        nkx::label(ctx, "Up");
                    }
                }
            }

            nkx_row(ctx, 30, 1) { nkx::label(ctx, "Mouse Wheel"); }
            nkx_row(ctx, 20, 2) {
                nkx::label(ctx, "X: ", nkx::fixed(in.wheel().x, 2));
                nkx::label(ctx, "Y: ", nkx::fixed(in.wheel().y, 2));
            }
        }
    }
}
