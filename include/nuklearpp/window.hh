//
// Created by igor on 01/10/2026.
//

#pragma once

/**
 * @file window.hh
 * @brief Nuklear windows: the nkx::window scope and its nkx_window block macro, window flags, queries on the window
 * being built, and lookups and changes of windows by name.
 *
 * Every widget lives in a window. A window is begun every frame by a scope that ends it on every path; its body
 * runs only while it is open and not collapsed. A window is identified across frames by its name; a window not
 * begun in a frame is freed by Nuklear.
 *
 * @code
 * nkx_window(ctx, "Settings", {50, 50, 300, 200}, nkx::window_flags::title | nkx::window_flags::movable) {
 *     nkx_row(ctx, 30, 1) { if (nkx::button(ctx, "Close")) app.show_settings = false; }
 * }
 * @endcode
 */

#include <optional>

#include <failsafe/enforce.hh>
#include <nuklearpp/detail/flags.hh>
#include <nuklearpp/detail/string.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/macros.hh>
#include <nuklearpp/detail/scope_guard.hh>

namespace nkx {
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
    /// Lets window_flags values combine into nkx::flags<window_flags> with |, &, ^ and ~.
    NKX_DECLARE_FLAGS(window_flags);

    namespace detail {
        /**
         * @brief Ends the window (nk_end), then keeps a hidden window out of the focus.
         *
         * Nuklear's nk_clear takes the focus from a hidden window by pointing the window list's end at the window
         * before it, without unlinking it: the hidden window is lost (and recreated, without its state) as soon as
         * another window is added, or at once when it was the only one. So a hidden window moves to the bottom of
         * the stack, and the focus to the topmost visible window.
         */
        inline void end_window(nk_context* ctx) {
            struct nk_window* win = ctx->current;
            nk_end(ctx);
            if (win == nullptr || (win->flags & NK_WINDOW_HIDDEN) == 0) {
                return;
            }
            if (ctx->begin != win) {
                win->prev->next = win->next;
                if (win->next != nullptr) {
                    win->next->prev = win->prev;
                } else {
                    ctx->end = win->prev;
                }
                win->prev = nullptr;
                win->next = ctx->begin;
                ctx->begin->prev = win;
                ctx->begin = win;
            }
            if (ctx->active == win) {
                ctx->active = (ctx->end != nullptr && (ctx->end->flags & NK_WINDOW_HIDDEN) == 0) ? ctx->end : nullptr;
                if (ctx->active != nullptr) {
                    ctx->active->flags &= ~static_cast<nk_flags>(NK_WINDOW_ROM);
                }
            }
        }
    }

    /**
     * @brief Queries on the window being built: from an nkx::window scope (its methods), or from
     * nkx::current_window(ctx) anywhere inside the window's body (an nkx_window block, a helper function).
     *
     * Inside a group, content_region() is the group's area; inside a popup, every query is about the popup (it is
     * the window being built there).
     *
     * A view holds only the context: it describes whatever window is being built when a query is called.
     * Every query requires an open window (DEBUG_ENFORCE in a debug build).
     */
    class window_view {
        public:
            /// A view on the window being built in `ctx`; prefer nkx::current_window(ctx).
            explicit window_view(context_ref ctx) noexcept
                : m_ctx(ctx) {
            }

            /// Returns the whole window (header included) in screen coordinates.
            [[nodiscard]] nkx::rect bounds() const {
                check();
                return nk_window_get_bounds(m_ctx.native());
            }

            /// Returns the area left for widgets, in screen coordinates: the window without its header, borders and
            /// padding (a group's area inside a group).
            [[nodiscard]] nkx::rect content_region() const {
                check();
                return nk_window_get_content_region(m_ctx.native());
            }

            /// True if the window has the focus: it is on top and gets the keyboard.
            [[nodiscard]] bool focused() const {
                check();
                return nk_window_has_focus(m_ctx.native()) != 0;
            }

            /// True if the mouse is over the window (and not over a window above it).
            [[nodiscard]] bool hovered() const {
                check();
                return nk_window_is_hovered(m_ctx.native()) != 0;
            }

            /// Returns the scroll offset of the window's content, in pixels (a popup's inside a popup).
            [[nodiscard]] nkx::point scroll() const {
                check();
                nk_scroll offset{};
                nk_window_get_scroll(m_ctx.native(), &offset.x, &offset.y);
                return detail::from_scroll(offset.x, offset.y);
            }

            /// Scrolls the window's content to `offset`, in pixels; offsets past the end are clamped by Nuklear.
            void set_scroll(nkx::point offset) const {
                check();
                const nk_scroll s = detail::to_scroll(offset);
                nk_window_set_scroll(m_ctx.native(), s.x, s.y);
            }

        private:
            void check() const {
                DEBUG_ENFORCE(m_ctx.native()->current != nullptr && m_ctx.native()->current->layout != nullptr &&
                              "nkx window queries need an open window: inside its block, or `if (auto win = ...)`");
            }

            context_ref m_ctx;
    };

    /// Returns a view on the window being built, for queries inside its body (see nkx::window_view).
    [[nodiscard]] inline window_view current_window(context_ref ctx) noexcept {
        return window_view(ctx);
    }

    /**
     * @brief Returns the area the window being built lays out in, in screen coordinates, as far as it shows.
     *
     * That is the window's content region; inside a group, the group's, cut to what its parent shows of it; inside a
     * popup, the popup's. Works inside any window's body, a toolkit window's (nkx_ui_window) included.
     *
     * @pre A window is being built (DEBUG_ENFORCE in a debug build).
     */
    [[nodiscard]] inline nkx::rect content_region(context_ref ctx) {
        return current_window(ctx).content_region();
    }

    /**
     * @brief Window scope: nk_begin / nk_begin_titled on construction, nk_end on destruction.
     *
     * nk_end is always called, even when begin returned false (e.g. collapsed). Test the scope before
     * adding widgets:
     * @code
     * if (auto win = nkx::window(ctx, "Demo", bounds, window_flags::border | window_flags::title)) { ... }
     * if (auto win = nkx::window(ctx, app.show_tools, "Tools", bounds, flags | window_flags::closable)) { ... }
     * @endcode
     *
     * - Open state: with `bool& open`, your bool shows and hides the window, and its close button sets it to
     *   false. A hidden window keeps its position, size, scroll and collapsed state; reopening it brings it to the
     *   front. Call the scope every frame whether open or not (a window not begun in a frame is freed). The
     *   close button needs this overload: without it the window would stay hidden with no way back, so
     *   window_flags::closable without `open` traps in a debug build.
     * - Bounds: for movable or scalable windows only the first frame's bounds apply; afterwards Nuklear
     *   keeps its own position and size (use nkx::set_window_bounds and friends to change them).
     * - Name: identifies the window across frames. Nuklear stores at most NK_WINDOW_MAX_NAME - 1 characters
     *   of it, but identity uses a hash of the full name.
     * - Windows can't be nested; opening a window inside another trips a Nuklear assert.
     * - The queries (bounds(), content_region(), ...) are for an open window: call them inside the `if`, or use
     *   nkx::current_window(ctx) inside an nkx_window block.
     *
     * The block form: `nkx_window(ctx, "Demo", rect, flags) { ... }` (the body runs only while the window is open).
     */
    class [[nodiscard]] window : public detail::scope_guard<detail::end_rule::always, detail::end_window> {
        public:
            /**
             * @brief Begins a window whose title doubles as its name; changing the title creates a different window.
             *
             * @param ctx The context; no other window may be open.
             * @param title The title shown in the header and the window's identity (any string type).
             * @param bounds The window's position and size in screen coordinates. Movable or scalable windows use
             *        it only the first time they are begun.
             * @param wflags The window's flags; window_flags::closable is not allowed (use the `bool& open` form).
             */
            template<detail::text_like Title>
            window(context_ref ctx, const Title& title, nkx::rect bounds, flags<window_flags> wflags = {})
                : scope_guard(ctx, begin(ctx, nullptr, detail::to_null_terminated(title).c_str(), nullptr,
                                         bounds, wflags)) {
            }

            /**
             * @brief Begins a window with a stable name and a separate displayed title, which may change every frame.
             *
             * @param ctx The context; no other window may be open.
             * @param name The window's identity across frames.
             * @param title The text shown in the header.
             * @param bounds The window's position and size in screen coordinates (see the first constructor).
             * @param wflags The window's flags; window_flags::closable is not allowed (use the `bool& open` form).
             */
            template<detail::text_like Name, detail::text_like Title>
            window(context_ref ctx, const Name& name, const Title& title, nkx::rect bounds,
                   flags<window_flags> wflags = {})
                : scope_guard(ctx, begin(ctx, nullptr, detail::to_null_terminated(name).c_str(),
                                         detail::to_null_terminated(title).c_str(), bounds, wflags)) {
            }

            /**
             * @brief Begins a window that is shown while `open` is true.
             *
             * When `open` is false the window is still begun, but hidden: Nuklear keeps its position, size, scroll
             * and collapsed state. Setting `open` back to true shows the window again on top, with the focus.
             *
             * @param ctx The context; no other window may be open.
             * @param[in,out] open Shows or hides the window; the close button (window_flags::closable) sets it to
             *        false during the frame in which it is clicked.
             * @param title The title shown in the header and the window's identity.
             * @param bounds The window's position and size in screen coordinates (see the first constructor).
             * @param wflags The window's flags, window_flags::closable included if wanted.
             */
            template<detail::text_like Title>
            window(context_ref ctx, bool& open, const Title& title, nkx::rect bounds, flags<window_flags> wflags = {})
                : scope_guard(ctx, begin(ctx, &open, detail::to_null_terminated(title).c_str(), nullptr,
                                         bounds, wflags)) {
            }

            /**
             * @brief As the `open` form above, with a stable name and a separate displayed title.
             *
             * @param ctx The context; no other window may be open.
             * @param[in,out] open Shows or hides the window; the close button sets it to false.
             * @param name The window's identity across frames.
             * @param title The text shown in the header, which may change every frame.
             * @param bounds The window's position and size in screen coordinates (see the first constructor).
             * @param wflags The window's flags, window_flags::closable included if wanted.
             */
            template<detail::text_like Name, detail::text_like Title>
            window(context_ref ctx, bool& open, const Name& name, const Title& title, nkx::rect bounds,
                   flags<window_flags> wflags = {})
                : scope_guard(ctx, begin(ctx, &open, detail::to_null_terminated(name).c_str(),
                                         detail::to_null_terminated(title).c_str(), bounds, wflags)) {
            }

            /// Returns the window's queries (see nkx::window_view; nkx::current_window gives the same inside the
            /// body). The window must be open: call it inside `if (auto win = ...)` (DEBUG_ENFORCE).
            [[nodiscard]] window_view view() const {
                check_open();
                return window_view(context());
            }

            /// Returns the whole window (header included) in screen coordinates (see window_view::bounds).
            [[nodiscard]] nkx::rect bounds() const { return view().bounds(); }
            /// Returns the area left for widgets, in screen coordinates (see window_view::content_region).
            [[nodiscard]] nkx::rect content_region() const { return view().content_region(); }
            /// True if the window has the focus (see window_view::focused).
            [[nodiscard]] bool focused() const { return view().focused(); }
            /// True if the mouse is over the window (see window_view::hovered).
            [[nodiscard]] bool hovered() const { return view().hovered(); }
            /// Returns the scroll offset of the window's content, in pixels (see window_view::scroll).
            [[nodiscard]] nkx::point scroll() const { return view().scroll(); }
            /// Scrolls the window's content to `offset`, in pixels (see window_view::set_scroll).
            void set_scroll(nkx::point offset) const { view().set_scroll(offset); }

        private:
            /// Begins the window; `name` doubles as the title when `title` is null, and `open` is null for the forms
            /// without it. Returns true if the body should run.
            static bool begin(context_ref ctx, bool* open, const char* name, const char* title,
                              struct nk_rect bounds, flags<window_flags> wflags) {
                nk_context* native = ctx.native();
                nk_flags nflags = detail::to_nk(wflags);
                if (open == nullptr) {
                    DEBUG_ENFORCE(!wflags.has(window_flags::closable) &&
                                  "nkx::window: window_flags::closable needs the `bool& open` overload, or the closed "
                                  "window could never be reopened");
                    return nk_begin_titled(native, name, title ? title : name, bounds, nflags) != 0;
                }
                if (*open) {
                    struct nk_window* existing = nk_window_find(native, name);
                    if (existing != nullptr && (existing->flags & NK_WINDOW_HIDDEN) != 0) {
                        existing->flags &= ~static_cast<nk_flags>(NK_WINDOW_HIDDEN); // reopened: show it on top
                        nk_window_set_focus(native, name);
                    }
                } else {
                    nflags |= NK_WINDOW_HIDDEN; // begun but hidden: Nuklear keeps its state
                }
                const bool shown = nk_begin_titled(native, name, title ? title : name, bounds, nflags) != 0;
                // The close button hides the window's panel inside nk_begin (Nuklear moves that to the window at
                // nk_end): the window stays alive, hidden, until `open` is set again
                const struct nk_panel* layout = native->current->layout;
                if (*open && layout != nullptr && (layout->flags & NK_WINDOW_HIDDEN) != 0) {
                    *open = false;
                }
                return shown;
            }

            void check_open() const {
                DEBUG_ENFORCE(static_cast<bool>(*this) &&
                              "nkx::window: queries need an open window; call them inside `if (auto win = ...)`");
            }
    };

    /// The state of a window, as returned by nkx::find_window.
    struct window_info {
        nkx::rect bounds{}; ///< The window's bounds in screen coordinates, as last begun.
        bool collapsed = false;  ///< Collapsed (minimized) to its header.
        bool hidden = false;     ///< Hidden: closed by its close button, or its `open` flag is false.
        bool focused = false;    ///< On top and getting the keyboard (never true for a hidden window).
    };

    /**
     * @brief Looks up a window by name.
     *
     * Unlike nk_window_is_closed / nk_window_is_hidden, a window that doesn't exist yet isn't reported as closed.
     *
     * @param ctx The context; may be called anywhere, inside or outside a window.
     * @param name The window's name (its title for the forms without a separate name).
     * @return The window's state, or std::nullopt if it doesn't exist (never begun, or freed after a frame in which
     *         it was not begun).
     */
    template<detail::text_like Name>
    [[nodiscard]] std::optional<window_info> find_window(context_ref ctx, const Name& name) {
        const struct nk_window* win = nk_window_find(ctx.native(), detail::to_null_terminated(name).c_str());
        if (win == nullptr) {
            return std::nullopt;
        }
        const bool hidden = (win->flags & NK_WINDOW_HIDDEN) != 0;
        return window_info{
            .bounds = win->bounds,
            .collapsed = (win->flags & NK_WINDOW_MINIMIZED) != 0,
            .hidden = hidden,
            .focused = !hidden && win == ctx.native()->active
        };
    }

    namespace detail {
        /// Runs `apply(native, name)` if the window exists; returns whether it did.
        template<typename Name, typename Apply>
        bool with_window(context_ref ctx, const Name& name, Apply apply) {
            const auto text = to_null_terminated(name);
            if (nk_window_find(ctx.native(), text.c_str()) == nullptr) {
                return false;
            }
            apply(ctx.native(), text.c_str());
            return true;
        }
    }

    /**
     * @brief Moves and resizes a window by name, from the next time it is begun.
     *
     * Only movable or scalable windows keep the new bounds: the others take the bounds given to nkx::window every
     * frame.
     *
     * @param ctx The context.
     * @param name The window's name.
     * @param bounds The new bounds in screen coordinates.
     * @return False, doing nothing, if the window doesn't exist yet: for the first placement, pass the bounds to
     *         nkx::window.
     */
    template<detail::text_like Name>
    bool set_window_bounds(context_ref ctx, const Name& name, nkx::rect bounds) {
        return detail::with_window(ctx, name, [&](nk_context* native, const char* n) {
            nk_window_set_bounds(native, n, bounds);
        });
    }

    /// Moves a window by name to `position` (its top-left corner, screen coordinates); false if it doesn't exist
    /// (see nkx::set_window_bounds).
    template<detail::text_like Name>
    bool set_window_position(context_ref ctx, const Name& name, nkx::point position) {
        return detail::with_window(ctx, name, [&](nk_context* native, const char* n) {
            nk_window_set_position(native, n, position);
        });
    }

    /// Resizes a window by name to `size` in pixels; false if it doesn't exist (see nkx::set_window_bounds).
    template<detail::text_like Name>
    bool set_window_size(context_ref ctx, const Name& name, nkx::size size) {
        return detail::with_window(ctx, name, [&](nk_context* native, const char* n) {
            nk_window_set_size(native, n, size);
        });
    }

    /// Brings a window by name to the front and gives it the keyboard; returns false, doing nothing, if it doesn't
    /// exist.
    template<detail::text_like Name>
    bool focus_window(context_ref ctx, const Name& name) {
        return detail::with_window(ctx, name, [](nk_context* native, const char* n) {
            nk_window_set_focus(native, n);
        });
    }

    /// Collapses a window by name to its header (`collapsed` true), or expands it (false); returns false, doing
    /// nothing, if it doesn't exist.
    template<detail::text_like Name>
    bool set_window_collapsed(context_ref ctx, const Name& name, bool collapsed) {
        return detail::with_window(ctx, name, [&](nk_context* native, const char* n) {
            nk_window_collapse(native, n, collapsed ? NK_MINIMIZED : NK_MAXIMIZED);
        });
    }

}

/**
 * @brief A window block. The body runs only while the window is open and not collapsed; an `else` after the block
 * doesn't compile.
 *
 * Forms (`bounds` = any rectangle, or {x, y, w, h}; `flags` = nkx::window_flags::title | border | movable | ...,
 * optional):
 * - `nkx_window(ctx, title, bounds, [flags])`               the title is also the window's identity
 * - `nkx_window(ctx, name, title, bounds, [flags])`         `name` is the identity, `title` can change
 * - `nkx_window(ctx, open, title, bounds, [flags])`         `bool& open` shows/hides it; the close button clears it
 * - `nkx_window(ctx, open, name, title, bounds, [flags])`   both
 *
 * For movable or scalable windows only the first frame's bounds apply. Inside, nkx::current_window(ctx) gives the
 * window's queries (bounds, content region, scroll, ...).
 * @code
 * nkx_window(ctx, "Settings", {50, 50, 300, 200}, nkx::window_flags::title | nkx::window_flags::movable) { ... }
 * nkx_window(ctx, app.show_tools, "Tools", {400, 50, 200, 300},
 *            nkx::window_flags::title | nkx::window_flags::closable) { ... }
 * @endcode
 * @see nkx::window
 */
#define nkx_window(...) \
    NKX_SCOPE_IF_OPEN(::nkx::window, nkx_window_, __VA_ARGS__)

