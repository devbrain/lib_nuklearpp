//
// Created by igor on 01/10/2026.
//

#pragma once

#include <optional>

#include <failsafe/enforce.hh>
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
     * @brief Window scope: nk_begin / nk_begin_titled on construction, nk_end on destruction.
     *
     * nk_end is always called, even when begin returned false (e.g. minimized). Test the scope before
     * adding widgets:
     * @code
     * if (auto win = nk::window(ctx, "Demo", bounds, window_flags::border | window_flags::title)) { ... }
     * if (auto win = nk::window(ctx, app.show_tools, "Tools", bounds, flags | window_flags::closable)) { ... }
     * @endcode
     *
     * - Open state: with `bool& open`, your bool shows and hides the window, and its close button sets it to
     *   false. A hidden window keeps its position, size, scroll and collapsed state; reopening it brings it to the
     *   front. Call the scope every frame whether open or not (a window not begun in a frame is freed). The
     *   close button needs this overload: without it the window would stay hidden with no way back.
     * - Bounds: for movable or scalable windows only the first frame's bounds apply; afterwards Nuklear
     *   keeps its own position and size (use nk::set_window_bounds and friends to change them).
     * - Name: identifies the window across frames. Nuklear stores at most NK_WINDOW_MAX_NAME - 1 characters
     *   of it, but identity uses a hash of the full name.
     * - Windows can't be nested; opening a window inside another trips a Nuklear assert.
     * - The queries (bounds(), content_region(), ...) are for an open window: call them inside the `if`.
     */
    class [[nodiscard]] window : public detail::scope_guard<detail::end_rule::always, detail::end_window> {
        public:
            /// The title doubles as the window's name; changing it creates a different window
            template<detail::text_like Title, detail::rect_like Rect>
            window(context_ref ctx, const Title& title, const Rect& bounds, flags<window_flags> wflags = {})
                : scope_guard(ctx, begin(ctx, nullptr, detail::to_null_terminated(title).c_str(), nullptr,
                                         detail::to_nk(bounds), wflags)) {
            }

            /// Separate stable name and displayed title, so the title can change every frame
            template<detail::text_like Name, detail::text_like Title, detail::rect_like Rect>
            window(context_ref ctx, const Name& name, const Title& title, const Rect& bounds,
                   flags<window_flags> wflags = {})
                : scope_guard(ctx, begin(ctx, nullptr, detail::to_null_terminated(name).c_str(),
                                         detail::to_null_terminated(title).c_str(), detail::to_nk(bounds), wflags)) {
            }

            /// Shown while `open` is true; the close button (window_flags::closable) sets it to false
            template<detail::text_like Title, detail::rect_like Rect>
            window(context_ref ctx, bool& open, const Title& title, const Rect& bounds, flags<window_flags> wflags = {})
                : scope_guard(ctx, begin(ctx, &open, detail::to_null_terminated(title).c_str(), nullptr,
                                         detail::to_nk(bounds), wflags)) {
            }

            /// `open`, with a separate stable name and displayed title
            template<detail::text_like Name, detail::text_like Title, detail::rect_like Rect>
            window(context_ref ctx, bool& open, const Name& name, const Title& title, const Rect& bounds,
                   flags<window_flags> wflags = {})
                : scope_guard(ctx, begin(ctx, &open, detail::to_null_terminated(name).c_str(),
                                         detail::to_null_terminated(title).c_str(), detail::to_nk(bounds), wflags)) {
            }

            /// The whole window (header included) in screen coordinates
            [[nodiscard]] struct nk_rect bounds() const {
                check_open();
                return nk_window_get_bounds(context());
            }

            /// The area left for widgets: the window without its header, borders and padding
            [[nodiscard]] struct nk_rect content_region() const {
                check_open();
                return nk_window_get_content_region(context());
            }

            /// The window has the focus: it is on top and gets the keyboard
            [[nodiscard]] bool focused() const {
                check_open();
                return nk_window_has_focus(context()) != 0;
            }

            /// The mouse is over the window (and not over a window above it)
            [[nodiscard]] bool hovered() const {
                check_open();
                return nk_window_is_hovered(context()) != 0;
            }

            /// The scroll offset of the window's content, in pixels
            [[nodiscard]] struct nk_vec2 scroll() const {
                check_open();
                nk_uint x = 0;
                nk_uint y = 0;
                nk_window_get_scroll(context(), &x, &y);
                return nk_vec2(static_cast<float>(x), static_cast<float>(y));
            }

            /// Scrolls the content; negative offsets count as 0, offsets past the end are clamped by Nuklear
            template<detail::vector2_like Offset>
            void set_scroll(const Offset& offset) const {
                check_open();
                const struct nk_vec2 o = detail::to_nk(offset);
                nk_window_set_scroll(context(), o.x > 0 ? static_cast<nk_uint>(o.x) : 0u,
                                     o.y > 0 ? static_cast<nk_uint>(o.y) : 0u);
            }

        private:
            /// `name` doubles as the title when `title` is null
            static bool begin(context_ref ctx, bool* open, const char* name, const char* title,
                              struct nk_rect bounds, flags<window_flags> wflags) {
                nk_context* native = ctx.native();
                nk_flags nflags = detail::to_nk(wflags);
                if (open == nullptr) {
                    DEBUG_ENFORCE(!wflags.has(window_flags::closable) &&
                                  "nk::window: window_flags::closable needs the `bool& open` overload, or the closed "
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
                              "nk::window: queries need an open window; call them inside `if (auto win = ...)`");
            }
    };

    /// The state of a window, from nk::find_window
    struct window_info {
        struct nk_rect bounds{}; ///< in screen coordinates, as last drawn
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
     * the window doesn't exist yet: for the first placement, pass the bounds to nk::window.
     *
     * Only movable or scalable windows keep it: the others take the bounds given to nk::window every frame.
     */
    template<detail::text_like Name, detail::rect_like Rect>
    bool set_window_bounds(context_ref ctx, const Name& name, const Rect& bounds) {
        return detail::with_window(ctx, name, [&](nk_context* native, const char* n) {
            nk_window_set_bounds(native, n, detail::to_nk(bounds));
        });
    }

    /// Moves a window by name (see nk::set_window_bounds)
    template<detail::text_like Name, detail::vector2_like Position>
        requires (!detail::rect_like<Position>)
    bool set_window_position(context_ref ctx, const Name& name, const Position& position) {
        return detail::with_window(ctx, name, [&](nk_context* native, const char* n) {
            nk_window_set_position(native, n, detail::to_nk(position));
        });
    }

    /// Resizes a window by name (see nk::set_window_bounds)
    template<detail::text_like Name, detail::vector2_like Size>
        requires (!detail::rect_like<Size>)
    bool set_window_size(context_ref ctx, const Name& name, const Size& size) {
        return detail::with_window(ctx, name, [&](nk_context* native, const char* n) {
            nk_window_set_size(native, n, detail::to_nk(size));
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
    bool collapse_window(context_ref ctx, const Name& name, bool collapsed) {
        return detail::with_window(ctx, name, [&](nk_context* native, const char* n) {
            nk_window_collapse(native, n, collapsed ? NK_MINIMIZED : NK_MAXIMIZED);
        });
    }

    /**
     * @brief The UI uses the mouse: it is over a window, or a widget is being held (e.g. a slider dragged out of
     * its window). Ask after building the frame's UI, and keep the mouse from your scene while it is true.
     */
    [[nodiscard]] inline bool wants_mouse(context_ref ctx) {
        return nk_window_is_any_hovered(ctx.native()) != 0 || nk_item_is_any_active(ctx.native()) != 0;
    }
}
