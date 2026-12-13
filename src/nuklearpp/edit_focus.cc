/**
 * @file edit_focus.cc
 * @brief What a text field reported of the keyboard, in its window's Nuklear table, a popup's in its parent's
 * (nkx::detail::note_edit_focus)
 */

#include <nuklearpp/detail/edit_focus.hh>

#include "window_values.h"

namespace nkx::detail {
    bool note_edit_focus(nk_context* ctx, nk_hash name, bool focused) noexcept {
        nk_window* win = ctx->current;
        if (win == nullptr) {
            return false;
        }
        // A popup's fields (blocking or not: a popup has a parent window, and no popups of its own) keep their
        // records in the parent's table: Nuklear zeroes a popup's window to open another popup of the parent in it,
        // and the table pages it held would be lost. They are told from the parent's own fields (kind none) and
        // from another popup's by the popup's kind, its own panel's (the parent's popup type is set by calls of
        // other popups too: a tooltip's that doesn't open), and its identity in the parent: a contextual menu's,
        // its count (its parent's popup name is another popup's); any other's, that name (a combo's count, a menu's
        // or a blocking popup's title)
        nk_window* owner = win;
        nk_hash field[3] = {static_cast <nk_hash>(NK_PANEL_NONE), 0, name};
        if (win->parent != nullptr) {
            owner = win->parent;
            const struct nk_panel* panel = win->layout; // (a group's, inside the popup: up to the popup's own)
            constexpr int popup_kinds = NK_PANEL_SET_POPUP;
            while (panel != nullptr && (static_cast <int>(panel->type) & popup_kinds) == 0) {
                panel = panel->parent;
            }
            const enum nk_panel_type kind = panel != nullptr ? panel->type : NK_PANEL_POPUP;
            field[0] = static_cast <nk_hash>(kind);
            field[1] = kind == NK_PANEL_CONTEXTUAL ? static_cast <nk_hash>(owner->popup.active_con)
                                                   : owner->popup.name;
        }
        // The field's key, apart from the keys Nuklear makes of names; the value: the frame (Nuklear's count, from 1)
        // the field last had the keyboard, 0 for none since
        static constexpr char tag[] = "nkx.edit.focus";
        const nk_hash key = nk_murmur_hash(field, static_cast <int>(sizeof field),
                                           nk_murmur_hash(tag, static_cast <int>(sizeof tag - 1), 0));
        const nk_uint frame = ctx->seq;
        nk_uint* last = nkx_find_window_value(owner, key);
        const bool had = last != nullptr && *last != 0 && (*last == frame || *last + 1 == frame);
        if (focused) {
            if (last != nullptr) {
                *last = frame;
            } else {
                // (none when the pool is full: the loss goes untold)
                (void) nkx_add_window_value(ctx, owner, key, frame);
            }
        } else if (last != nullptr) {
            *last = 0;
        }
        return had && !focused;
    }
}
