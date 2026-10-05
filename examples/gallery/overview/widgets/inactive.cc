/**
 * @file inactive.cc
 * @brief Widgets / "Inactive": a button disabled by a checkbox
 */

#include "widgets.hh"

#include <sdlpp/core/sdl.hh> // SDL_Log

namespace gallery::overview::widgets {
    void inactive_section::draw(nkx::context_ref ctx) {
        nkx_tree(ctx, nkx::tree_kind::node, "Inactive") {
            nkx_row(ctx, 30, 1) {
                nkx::checkbox(ctx, inactive, "Inactive");
            }
            nkx_row(ctx, 30, 1, 80.0f) {
                nkx_disabled(ctx, inactive) {
                    if (nkx::button(ctx, "button")) {
                        SDL_Log("button pressed");
                    }
                }
            }
        }
    }
}
