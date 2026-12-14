/**
 * @file edit_focus.cc
 * @brief What a text field reported of the keyboard, in its window's Nuklear table, a popup's in its parent's
 * (nkx::detail::note_edit_focus), and whether one with the keyboard uses Enter itself (note_edit_enter)
 */

#include <nuklearpp/detail/edit_focus.hh>

#include "window_values.h"

#include <cstddef>

namespace nkx::detail {
    namespace {
        /// The key of a field's record tagged `tag` (its own tag, apart from the keys Nuklear makes of names), the
        /// field told by `field`: its popup's kind and identity (none: the window's own field), its name
        template<std::size_t N>
        [[nodiscard]] nk_hash record_key(const char (&tag)[N], const nk_hash (&field)[3]) noexcept {
            return nk_murmur_hash(field, static_cast <int>(sizeof field),
                                  nk_murmur_hash(tag, static_cast <int>(N - 1), 0));
        }

        /// Whether frame `noted` (Nuklear's count, from 1; 0 for none) is this frame or the last
        [[nodiscard]] bool this_or_last_frame(const nk_context* ctx, nk_uint noted) noexcept {
            return noted != 0 && (noted == ctx->seq || noted + 1 == ctx->seq);
        }

        /// Notes frame `ctx->seq` in record `key` of `owner` when `on`, else 0 (no record made for 0: none means
        /// 0); none when the pool is full
        void note_frame(nk_context* ctx, nk_window* owner, nk_hash key, bool on) noexcept {
            nk_uint* noted = nkx_find_window_value(owner, key);
            if (on) {
                if (noted != nullptr) {
                    *noted = ctx->seq;
                } else {
                    (void) nkx_add_window_value(ctx, owner, key, ctx->seq);
                }
            } else if (noted != nullptr) {
                *noted = 0;
            }
        }

        constexpr char k_enter_tag[] = "nkx.edit.enter";

        /// The key of a window's own field `name`'s Enter record
        [[nodiscard]] nk_hash enter_key(nk_hash name) noexcept {
            const nk_hash field[3] = {static_cast <nk_hash>(NK_PANEL_NONE), 0, name};
            return record_key(k_enter_tag, field);
        }
    }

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
        // The value: the frame the field last had the keyboard, 0 for none since (none when the pool is full: the
        // loss goes untold)
        static constexpr char tag[] = "nkx.edit.focus";
        const nk_hash key = record_key(tag, field);
        const nk_uint* last = nkx_find_window_value(owner, key);
        const bool had = last != nullptr && this_or_last_frame(ctx, *last);
        note_frame(ctx, owner, key, focused);
        return had && !focused;
    }

    void note_edit_enter(nk_context* ctx, nk_hash name, bool takes_enter) noexcept {
        nk_window* win = ctx->current;
        if (win == nullptr || win->parent != nullptr) {
            return; // (a popup's field: the toolkit doesn't ask)
        }
        // The value: the frame the field, with the keyboard, last used Enter itself; 0 for not
        note_frame(ctx, win, enter_key(name), takes_enter);
    }

    bool edit_takes_enter(const nk_context* ctx, const nk_window& w, nk_hash name) noexcept {
        if (w.parent != nullptr) {
            return false;
        }
        const nk_uint* noted = nkx_find_window_value(&w, enter_key(name));
        return noted != nullptr && this_or_last_frame(ctx, *noted);
    }
}
