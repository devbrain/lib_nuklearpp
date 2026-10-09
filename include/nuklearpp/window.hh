//
// Created by igor on 01/10/2026.
//

#pragma once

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
    NKX_DECLARE_FLAGS(window_flags);

    namespace detail {
        /**
         * @brief nk_end, then keeps a hidden window out of the focus.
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
     * Inside a group, content_region() is the group's area; inside a popup, everything is about the popup (it is
     * the window being built there).
     */
    class window_view {
        public:
            explicit window_view(context_ref ctx) noexcept
                : m_ctx(ctx) {
            }

            /// The whole window (header included) in screen coordinates
            [[nodiscard]] nkx::rect bounds() const {
                check();
                return nk_window_get_bounds(m_ctx.native());
            }

            /// The area left for widgets: the window without its header, borders and padding
            [[nodiscard]] nkx::rect content_region() const {
                check();
                return nk_window_get_content_region(m_ctx.native());
            }

            /// The window has the focus: it is on top and gets the keyboard
            [[nodiscard]] bool focused() const {
                check();
                return nk_window_has_focus(m_ctx.native()) != 0;
            }

            /// The mouse is over the window (and not over a window above it)
            [[nodiscard]] bool hovered() const {
                check();
                return nk_window_is_hovered(m_ctx.native()) != 0;
            }

            /// The scroll offset of the window's content, in pixels (as for groups and popups)
            [[nodiscard]] nkx::point scroll() const {
                check();
                nk_scroll offset{};
                nk_window_get_scroll(m_ctx.native(), &offset.x, &offset.y);
                return detail::from_scroll(offset.x, offset.y);
            }

            /// Scrolls the content; offsets past the end are clamped by Nuklear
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

    /// The window being built, for queries inside its body (see nkx::window_view)
    [[nodiscard]] inline window_view current_window(context_ref ctx) noexcept {
        return window_view(ctx);
    }

    /// The area the window being built lays out in, on the screen, as far as it shows: its content region (a group's
    /// inside a group, cut to what its parent shows of it; a popup's inside a popup). Inside a window's body, a
    /// toolkit window's (nkx_ui_window) included
    [[nodiscard]] inline nkx::rect content_region(context_ref ctx) {
        return current_window(ctx).content_region();
    }

    /**
     * @brief Window scope: nk_begin / nk_begin_titled on construction, nk_end on destruction.
     *
     * nk_end is always called, even when begin returned false (e.g. minimized). Test the scope before
     * adding widgets:
     * @code
     * if (auto win = nkx::window(ctx, "Demo", bounds, window_flags::border | window_flags::title)) { ... }
     * if (auto win = nkx::window(ctx, app.show_tools, "Tools", bounds, flags | window_flags::closable)) { ... }
     * @endcode
     *
     * - Open state: with `bool& open`, your bool shows and hides the window, and its close button sets it to
     *   false. A hidden window keeps its position, size, scroll and collapsed state; reopening it brings it to the
     *   front. Call the scope every frame whether open or not (a window not begun in a frame is freed). The
     *   close button needs this overload: without it the window would stay hidden with no way back.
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
            /// The title doubles as the window's name; changing it creates a different window
            template<detail::text_like Title>
            window(context_ref ctx, const Title& title, nkx::rect bounds, flags<window_flags> wflags = {})
                : scope_guard(ctx, begin(ctx, nullptr, detail::to_null_terminated(title).c_str(), nullptr,
                                         bounds, wflags)) {
            }

            /// Separate stable name and displayed title, so the title can change every frame
            template<detail::text_like Name, detail::text_like Title>
            window(context_ref ctx, const Name& name, const Title& title, nkx::rect bounds,
                   flags<window_flags> wflags = {})
                : scope_guard(ctx, begin(ctx, nullptr, detail::to_null_terminated(name).c_str(),
                                         detail::to_null_terminated(title).c_str(), bounds, wflags)) {
            }

            /// Shown while `open` is true; the close button (window_flags::closable) sets it to false
            template<detail::text_like Title>
            window(context_ref ctx, bool& open, const Title& title, nkx::rect bounds, flags<window_flags> wflags = {})
                : scope_guard(ctx, begin(ctx, &open, detail::to_null_terminated(title).c_str(), nullptr,
                                         bounds, wflags)) {
            }

            /// `open`, with a separate stable name and displayed title
            template<detail::text_like Name, detail::text_like Title>
            window(context_ref ctx, bool& open, const Name& name, const Title& title, nkx::rect bounds,
                   flags<window_flags> wflags = {})
                : scope_guard(ctx, begin(ctx, &open, detail::to_null_terminated(name).c_str(),
                                         detail::to_null_terminated(title).c_str(), bounds, wflags)) {
            }

            /// The window's queries (see nkx::window_view; nkx::current_window gives the same inside the body)
            [[nodiscard]] window_view view() const {
                check_open();
                return window_view(context());
            }

            [[nodiscard]] nkx::rect bounds() const { return view().bounds(); }
            [[nodiscard]] nkx::rect content_region() const { return view().content_region(); }
            [[nodiscard]] bool focused() const { return view().focused(); }
            [[nodiscard]] bool hovered() const { return view().hovered(); }
            [[nodiscard]] nkx::point scroll() const { return view().scroll(); }
            void set_scroll(nkx::point offset) const { view().set_scroll(offset); }

        private:
            /// `name` doubles as the title when `title` is null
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

    /// The state of a window, from nkx::find_window
    struct window_info {
        nkx::rect bounds{}; ///< in screen coordinates, as last drawn
        bool collapsed = false;  ///< minimized to its header
        bool hidden = false;     ///< closed by its close button or its `open` flag
        bool focused = false;    ///< on top, getting the keyboard
    };

    /**
     * @brief Looks up a window by name: nullopt if it doesn't exist (never begun, or freed after a frame without it).
     *
     * Unlike nk_window_is_closed / nk_window_is_hidden, a window that doesn't exist yet isn't reported as closed.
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
        /// Runs `apply(native, name)` if the window exists; tells whether it did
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
     * @brief Moves and resizes a window by name, from the next time it is begun. Returns false (doing nothing) if
     * the window doesn't exist yet: for the first placement, pass the bounds to nkx::window.
     *
     * Only movable or scalable windows keep it: the others take the bounds given to nkx::window every frame.
     */
    template<detail::text_like Name>
    bool set_window_bounds(context_ref ctx, const Name& name, nkx::rect bounds) {
        return detail::with_window(ctx, name, [&](nk_context* native, const char* n) {
            nk_window_set_bounds(native, n, bounds);
        });
    }

    /// Moves a window by name (see nkx::set_window_bounds)
    template<detail::text_like Name>
    bool set_window_position(context_ref ctx, const Name& name, nkx::point position) {
        return detail::with_window(ctx, name, [&](nk_context* native, const char* n) {
            nk_window_set_position(native, n, position);
        });
    }

    /// Resizes a window by name (see nkx::set_window_bounds)
    template<detail::text_like Name>
    bool set_window_size(context_ref ctx, const Name& name, nkx::size size) {
        return detail::with_window(ctx, name, [&](nk_context* native, const char* n) {
            nk_window_set_size(native, n, size);
        });
    }

    /// Brings a window to the front and gives it the keyboard; false if it doesn't exist
    template<detail::text_like Name>
    bool focus_window(context_ref ctx, const Name& name) {
        return detail::with_window(ctx, name, [](nk_context* native, const char* n) {
            nk_window_set_focus(native, n);
        });
    }

    /// Collapses a window to its header, or expands it; false if it doesn't exist
    template<detail::text_like Name>
    bool set_window_collapsed(context_ref ctx, const Name& name, bool collapsed) {
        return detail::with_window(ctx, name, [&](nk_context* native, const char* n) {
            nk_window_collapse(native, n, collapsed ? NK_MINIMIZED : NK_MAXIMIZED);
        });
    }

}

/**
 * @brief A window. The body runs only while it is open and not minimized; an `else` after the block doesn't compile.
 *
 * Forms (`bounds` = any rectangle, or {x, y, w, h}; `flags` = nkx::window_flags::title | border | movable | ..., optional):
 * - `nkx_window(ctx, title, bounds, [flags])`               the title is also the window's identity
 * - `nkx_window(ctx, name, title, bounds, [flags])`         `name` is the identity, `title` can change
 * - `nkx_window(ctx, open, title, bounds, [flags])`         `bool& open` shows/hides it; the close button clears it
 * - `nkx_window(ctx, open, name, title, bounds, [flags])`   both
 *
 * For movable or scalable windows only the first frame's bounds apply. Inside, nkx::current_window(ctx) gives the
 * window's queries (bounds, content region, scroll, ...).
 * @code
 * nkx_window(ctx, "Settings", {50, 50, 300, 200}, nkx::window_flags::title | nkx::window_flags::movable) { ... }
 * nkx_window(ctx, app.show_tools, "Tools", {400, 50, 200, 300}, nkx::window_flags::title | nkx::window_flags::closable) { ... }
 * @endcode
 * @see nkx::window
 */
#define nkx_window(...) \
    NKX_SCOPE_IF_OPEN(::nkx::window, nkx_window_, __VA_ARGS__)

