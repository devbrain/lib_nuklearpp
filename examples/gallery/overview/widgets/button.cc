/**
 * @file button.cc
 * @brief Widgets / "Button": text, repeater, color and symbol buttons
 */

#include "widgets.hh"

#include <sdlpp/core/sdl.hh> // SDL_Log

namespace gallery::overview::widgets {
    void button_section(nkx::context_ref ctx) {
        nkx_tree(ctx, nkx::tree_kind::node, "Button") {
            nkx_row(ctx, 30, 3, 100.0f) {
                if (nkx::button(ctx, "Button")) {
                    SDL_Log("Button pressed!");
                }
                if (nkx::button(ctx, {.repeat = true}, "Repeater")) {
                    SDL_Log("Repeater is being pressed!");
                }
                (void)nkx::color_button(ctx, nkx::color(0, 0, 255));
            }

            nkx_grid(ctx, 25, 8, 25.0f) {
                using nkx::symbol;
                for (const symbol s : {symbol::circle_solid, symbol::circle_outline, symbol::rect_solid,
                                       symbol::rect_outline, symbol::triangle_up, symbol::triangle_up_outline,
                                       symbol::triangle_down, symbol::triangle_down_outline, symbol::triangle_left,
                                       symbol::triangle_left_outline, symbol::triangle_right,
                                       symbol::triangle_right_outline}) {
                    (void)nkx::button(ctx, s);
                }
            }

            nkx_row(ctx, 30, 2, 100.0f) {
                (void)nkx::button(ctx, nkx::symbol::triangle_left, "prev");
                (void)nkx::button(ctx, "next", nkx::symbol::triangle_right);
            }
        }
    }
}
