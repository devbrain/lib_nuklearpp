#pragma once

/**
 * @file property_state.hh
 * @brief A window's property being typed into or dragged, and its text field state: what nkx::property, the text
 * fields and the toolkit share of them (internal)
 */

#include <nuklearpp/nuklear.hh>

#include <algorithm>
#include <limits>

namespace nkx::detail {
    /// A window's text field state naming no field (fields are named by their count in the window, from 0): a
    /// property's, which nk_property marks active naming none
    inline constexpr nk_hash no_edit_field = std::numeric_limits <nk_hash>::max();

    /**
     * @brief Ends `win`'s property being typed into or dragged, as Nuklear does when another property takes over:
     * the typed text is saved, then committed as the property is next built; a drag lets the mouse go. The window's
     * text field state lets the keys go if it is the property's.
     */
    inline void end_property(nk_context* ctx, nk_window* win) noexcept {
        // (Nuklear's NK_PROPERTY_EDIT and NK_PROPERTY_DRAG: an enum of its implementation)
        constexpr int property_edit = 1;
        constexpr int property_drag = 2;
        nk_property_state& p = win->property;
        if (p.active == 0) {
            return;
        }
        if (p.state == property_edit) {
            p.prev_state = property_edit;
            p.prev_name = p.name;
            p.prev_length = p.length;
            std::copy_n(p.buffer, std::clamp(p.length, 0, NK_MAX_NUMBER_BUFFER), p.prev_buffer);
        } else if (p.state == property_drag) {
            ctx->input.mouse.grab = nk_false;
            ctx->input.mouse.grabbed = nk_false;
            ctx->input.mouse.ungrab = nk_true;
        }
        p.active = 0;
        p.state = 0;
        p.select_start = 0;
        p.select_end = 0;
        if (win->edit.name == no_edit_field) {
            win->edit.active = nk_false;
        }
    }
}
