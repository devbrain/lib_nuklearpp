//
// Created by igor on 01/10/2026.
//

#pragma once

#include <nuklearpp/detail/flags.hh>
#include <nuklearpp/detail/string.hh>
#include <nuklearpp/detail/geometry.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/scope_guard.hh>

namespace nk {
    /**
     * @brief Public window flags (Nuklear's nk_panel_flags).
     *
     * Nuklear's internal window state flags (nk_window_flags: ROM, HIDDEN, CLOSED, MINIMIZED, ...) are
     * deliberately absent; that state is managed by Nuklear and exposed through window queries instead.
     */
    enum class window_flags : nk_flags {
        border           = NK_WINDOW_BORDER,           ///< Draws a border around the window
        movable          = NK_WINDOW_MOVABLE,          ///< Can be moved by dragging the header
        scalable         = NK_WINDOW_SCALABLE,         ///< Can be resized by dragging the bottom-right corner
        closable         = NK_WINDOW_CLOSABLE,         ///< Adds a close button to the header
        minimizable      = NK_WINDOW_MINIMIZABLE,      ///< Adds a minimize button to the header
        no_scrollbar     = NK_WINDOW_NO_SCROLLBAR,     ///< Removes the scrollbar
        title            = NK_WINDOW_TITLE,            ///< Shows the title in the header
        scroll_auto_hide = NK_WINDOW_SCROLL_AUTO_HIDE, ///< Hides the scrollbar after a period of inactivity
        background       = NK_WINDOW_BACKGROUND,       ///< Keeps the window behind all other windows
        scale_left       = NK_WINDOW_SCALE_LEFT,       ///< Puts the resize handle at the bottom-left corner
        no_input         = NK_WINDOW_NO_INPUT          ///< Ignores input (mouse, keyboard) for the window
    };
    NK_DECLARE_FLAGS(window_flags);

    /**
     * @brief Window scope: nk_begin / nk_begin_titled on construction, nk_end on destruction.
     *
     * nk_end is always called, even when begin returned false (e.g. minimized). Test the scope before
     * adding widgets:
     * @code
     * if (auto win = nk::window(ctx, "Demo", bounds, window_flags::border | window_flags::title)) { ... }
     * @endcode
     *
     * - Bounds: for movable or scalable windows only the first frame's bounds apply; afterwards Nuklear
     *   keeps its own position and size (use the name-based setters to change them).
     * - Name: identifies the window across frames. Nuklear stores at most NK_WINDOW_MAX_NAME - 1 characters
     *   of it, but identity uses a hash of the full name.
     * - Windows can't be nested; opening a window inside another trips a Nuklear assert.
     */
    class [[nodiscard]] window : public detail::scope_guard<detail::end_rule::always, nk_end> {
        public:
            /// The title doubles as the window's name; changing it creates a different window
            template<detail::text_like Title, detail::rect_like Rect>
            window(context_ref ctx, const Title& title, const Rect& bounds, flags<window_flags> wflags = {})
                : scope_guard(ctx,
                              nk_begin(ctx,
                                       detail::to_null_terminated(title).c_str(),
                                       detail::to_nk(bounds),
                                       detail::to_nk(wflags)) != 0) {
            }

            /// Separate stable name and displayed title, so the title can change every frame
            template<detail::text_like Name, detail::text_like Title, detail::rect_like Rect>
            window(context_ref ctx, const Name& name, const Title& title, const Rect& bounds,
                   flags<window_flags> wflags = {})
                : scope_guard(ctx,
                              nk_begin_titled(ctx,
                                              detail::to_null_terminated(name).c_str(),
                                              detail::to_null_terminated(title).c_str(),
                                              detail::to_nk(bounds),
                                              detail::to_nk(wflags)) != 0) {
            }
    };
}