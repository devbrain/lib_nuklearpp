#pragma once

/**
 * @file edit_focus.hh
 * @brief What a text field reported of the keyboard, remembered across frames in its window's Nuklear table (a
 * popup's field: in the popup's parent's), so it reports a loss however the keyboard went: a click on a field
 * placed before it, a request (a field's focus, the toolkit's Tab, nkx::unfocus_edit), scrolled out of view. And
 * whether a field with the keyboard uses Enter itself, for the toolkit's Enter (a default button, a dialog's answer).
 *
 * It lives in the library: Nuklear's table functions are its own (internal to its implementation), not its API.
 */

#include <nuklearpp/detail/export.hh>
#include <nuklearpp/nuklear.hh>

namespace nkx::detail {
    /**
     * @brief Notes whether the current window's field `name` (its Nuklear identity, the window's field count before
     * it) has the keyboard after its Nuklear call, and tells whether it lost the keyboard since it last reported having
     * it.
     *
     * The field reported having it when it was last built, in this frame or the last, and hasn't it now: a field
     * not built in a frame forgets it had the keyboard (Nuklear's garbage collector may also free the table page then,
     * as it does a group's scroll offset). A popup's fields keep theirs in its parent's table. A pool that is full
     * keeps none (a fixed-memory context: Nuklear asserts there, as for its own).
     *
     * @pre Inside a window.
     */
    [[nodiscard]] NUKLEARPP_EXPORT bool note_edit_focus(nk_context* ctx, nk_hash name, bool focused) noexcept;

    /**
     * @brief Notes whether the current window's field `name`, which has the keyboard after its Nuklear call, uses
     * Enter itself (a multi-line field: a new line), so the toolkit leaves Enter to it as it does to its own.
     *
     * A popup's field notes nothing: the toolkit asks only of a window's own fields (edit_takes_enter). A pool that
     * is full keeps none.
     *
     * @pre Inside a window.
     */
    NUKLEARPP_EXPORT void note_edit_enter(nk_context* ctx, nk_hash name, bool takes_enter) noexcept;

    /**
     * @brief Tells whether field `name` of window `w` (not a popup) uses Enter itself, as it noted when last built
     * with the keyboard, in this frame or the last (a field not built since forgets it, so one that took its
     * identity doesn't inherit it).
     */
    [[nodiscard]] NUKLEARPP_EXPORT bool edit_takes_enter(const nk_context* ctx, const nk_window& w,
                                                         nk_hash name) noexcept;
}
