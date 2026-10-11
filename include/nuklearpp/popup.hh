//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file popup.hh
 * @brief Popups over the current window: popup boxes, right-click context menus and tooltips.
 *
 * All three are Nuklear popups: small windows owned by the window being built, with their own rows of widgets.
 * nkx::popup (nkx_popup) is shown while a bool you own is true; nkx::context_menu (nkx_context_menu) opens on a
 * right-click inside an area; nkx::tooltip() and nkx::tooltip_panel (nkx_tooltip_panel) show at the mouse for the
 * frame they are called in. A window shows one popup at a time, menus and tooltips included.
 *
 * @code
 * const auto clear = nkx::button(ctx, "Clear");
 * if (clear) { app.confirm_clear = true; }
 * if (clear.hovered) { nkx::tooltip(ctx, "Removes all ", count, " entries"); }
 * nkx_popup(ctx, app.confirm_clear, "Confirm", {20, 40, 220, 90}) {
 *     nkx_row(ctx, 25, 1) { nkx::label(ctx, "Remove everything?"); }
 *     nkx_row(ctx, 25, 2) {
 *         if (nkx::button(ctx, "Yes")) { clear_all(); app.confirm_clear = false; }
 *         if (nkx::button(ctx, "No")) { app.confirm_clear = false; }
 *     }
 * }
 * @endcode
 */

#include <optional>
#include <string_view>
#include <type_traits>

#include <failsafe/enforce.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/macros.hh>
#include <nuklearpp/detail/flags.hh>
#include <nuklearpp/geometry.hh>
#include <nuklearpp/detail/scope_guard.hh>
#include <nuklearpp/detail/string.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>

namespace nkx {
    // =========================================================================
    // nkx::popup
    // =========================================================================

    /// Popup flags: the subset of window flags that is meaningful for a popup (it always has a border).
    enum class popup_flags : nk_flags {
        title            = NK_WINDOW_TITLE,           ///< Shows the title in a header.
        closable         = NK_WINDOW_CLOSABLE,        ///< Adds a close button to the header.
        no_scrollbar     = NK_WINDOW_NO_SCROLLBAR,    ///< Removes the scrollbar.
        scroll_auto_hide = NK_WINDOW_SCROLL_AUTO_HIDE ///< Hides the scrollbar after a period of inactivity.
    };

    /// Lets popup_flags values combine into nkx::flags<popup_flags> with |, &, ^ and ~.
    NKX_DECLARE_FLAGS(popup_flags);

    /// Options of nkx::popup:
    /// `nkx_popup(ctx, {.flags = nkx::popup_flags::title, .fit_height = true}, open, "About", rect)`.
    struct popup_options {
        nkx::flags <popup_flags> flags{}; ///< The popup's flags; empty (the default) is a plain bordered box.
        /// Shrink the height to the content, with the bounds' height as the maximum (Nuklear's dynamic popup).
        bool fit_height = false;
    };

    /**
     * @brief A popup window over the current window, shown while `open` is true.
     *
     * @code
     * nkx_popup(ctx, app.show_error, "Error", {20, 100, 220, 90}) {
     *     nkx_row(ctx, 25, 1) { nkx::label(ctx, "A terrible error has occurred"); }
     *     nkx_row(ctx, 25, 2) {
     *         if (nkx::button(ctx, "OK")) app.show_error = false;   // closes it
     *     }
     * }
     * @endcode
     *
     * - `open` is the state: nothing is drawn while it is false. Setting it to false (inside the popup or
     *   elsewhere) closes the popup; when the popup is closed otherwise (its close button, nkx::close_menu inside
     *   it), `open` becomes false. Nuklear itself would show the popup again on the next begin.
     * - The popup blocks its window: the window and its parents take no input while it is open.
     * - `bounds` is relative to the window's content area. The title is the popup's identity (unique in the
     *   window, stable between frames) and is shown only with popup_flags::title.
     * - A window shows one popup at a time (menus, context menus and tooltips included): a popup requested while
     *   another is open isn't shown, and its `open` is set back to false.
     * - Inside the popup, nkx::current_window(ctx) refers to the popup, so its scroll() and set_scroll() are the
     *   popup's.
     * - Test it as a named object or use nkx_popup: testing a temporary doesn't compile.
     *
     * @see nkx_popup
     */
    class [[nodiscard]] popup {
        public:
            /**
             * @brief Begins the popup if `open` is true.
             * @param ctx The context.
             * @param options Flags and height fitting.
             * @param[in,out] open Whether the popup is shown; kept by reference and set to false when the popup
             *        can't be shown or is closed from inside. It must outlive the object.
             * @param title The popup's identity (and its header text with popup_flags::title).
             * @param bounds The popup's rectangle in pixels, relative to the window's content area.
             * @pre Inside a window, a non-empty title, and a positive size. A debug build traps otherwise; a release
             *      build doesn't show the popup and leaves `open` as it is.
             */
            template<detail::text_like Title>
            popup(context_ref ctx, const popup_options& options, bool& open, const Title& title, nkx::rect bounds)
                : m_ctx(ctx),
                  m_open(open),
                  m_shown(begin_popup(ctx, options, open, detail::to_nk_text(title).view(), bounds)) {
            }

            /**
             * @brief As above, a plain popup with the default options. To set options, pass them right after the
             * context: `nkx_popup(ctx, {.flags = nkx::popup_flags::title}, open, "About", rect)`.
             * @param ctx The context.
             * @param[in,out] open Whether the popup is shown; kept by reference.
             * @param title The popup's identity.
             * @param bounds The popup's rectangle in pixels, relative to the window's content area.
             */
            template<detail::text_like Title>
            popup(context_ref ctx, bool& open, const Title& title, nkx::rect bounds)
                : popup(ctx, popup_options{}, open, title, bounds) {
            }

            /**
             * @brief Ends the popup if it was shown. If `open` was cleared during the body, the popup is closed now;
             * if it was closed from inside (its close button, nkx::close_menu), `open` is set to false.
             */
            ~popup() {
                if (m_shown) {
                    nk_context* native = m_ctx.native();
                    if (detail::escape_pressed(native)) {
                        m_open = false; // Escape closes it, as a click outside does
                    }
                    if (!m_open) {
                        nk_popup_close(native); // unblock the window now; not beginning it again keeps it closed
                    } else if ((native->current->flags & NK_WINDOW_HIDDEN) != 0) {
                        m_open = false; // closed from inside (nkx::close_menu, nk_popup_close): keep it closed
                    }
                    nk_popup_end(native);
                }
            }

            popup(const popup&) = delete;             ///< Not copyable.
            popup& operator =(const popup&) = delete; ///< Not copyable.

            /// Rejects testing a temporary: the popup would end before its body runs.
            explicit operator bool() && noexcept = delete;

            /// True if the popup is shown this frame: its body should run.
            explicit operator bool() const & noexcept {
                return m_shown;
            }

            /**
             * @brief Returns the scroll offset of the popup's content, in pixels.
             * @pre The popup is shown. Checked by DEBUG_ENFORCE.
             */
            [[nodiscard]] nkx::point scroll() const {
                DEBUG_ENFORCE(m_shown && "nkx::popup::scroll: the popup isn't shown");
                nk_scroll offset{};
                nk_popup_get_scroll(m_ctx.native(), &offset.x, &offset.y);
                return detail::from_scroll(offset.x, offset.y);
            }

            /**
             * @brief Scrolls the popup's content.
             * @param offset The new scroll offset, in pixels.
             * @pre The popup is shown. Checked by DEBUG_ENFORCE.
             */
            void set_scroll(nkx::point offset) const {
                DEBUG_ENFORCE(m_shown && "nkx::popup::set_scroll: the popup isn't shown");
                const nk_scroll s = detail::to_scroll(offset);
                nk_popup_set_scroll(m_ctx.native(), s.x, s.y);
            }

        private:
            static bool begin_popup(context_ref ctx, const popup_options& options, bool& open, std::string_view title,
                                    struct nk_rect bounds) {
                DEBUG_ENFORCE(ctx.native()->current != nullptr && "nkx::popup must be used inside a window");
                DEBUG_ENFORCE(!title.empty() && "nkx::popup: the title identifies the popup; it must not be empty");
                DEBUG_ENFORCE(bounds.w > 0 && bounds.h > 0 && "nkx::popup: the size must be positive");
                if (!open || ctx.native()->current == nullptr || title.empty() || !(bounds.w > 0 && bounds.h > 0)) {
                    return false; // (a release build's misuse: not shown, `open` left as it is)
                }
                const auto text = detail::to_null_terminated(title);
                const bool shown = nk_popup_begin(ctx.native(), options.fit_height ? NK_POPUP_DYNAMIC : NK_POPUP_STATIC,
                                                  text.c_str(), detail::to_nk(options.flags), bounds) != 0;
                if (!shown) {
                    open = false;
                }
                return shown;
            }

            context_ref m_ctx;
            bool& m_open;
            bool m_shown;
    };

    // (Inside an nkx_popup block, nkx::current_window(ctx).scroll() and set_scroll() are the popup's)

    // =========================================================================
    // nkx::context_menu
    // =========================================================================

    /**
     * @brief Returns true if a popup is open in any window: an nkx::popup, a menu, a context menu, a combo box's or a
     * dropdown's list (Nuklear keeps one popup per window).
     *
     * Between frames it answers for the last frame. An application that quits on Escape asks it first: Escape
     * closes the open popup instead (the popups close themselves on Escape, as on a click outside them).
     * @param ctx The context.
     */
    [[nodiscard]] inline bool any_popup_open(context_ref ctx) noexcept {
        for (const struct nk_window* w = ctx.native()->begin; w != nullptr; w = w->next) {
            if (w->popup.win != nullptr && (w->popup.win->flags & NK_WINDOW_HIDDEN) == 0 &&
                (w->flags & NK_WINDOW_HIDDEN) == 0) {
                return true;
            }
        }
        return false;
    }

    /**
     * @brief A context menu: opens on a right-click inside `trigger`, with nkx::menu_item rows; closes when an item
     * is clicked, on a click outside it, or with nkx::close_menu.
     *
     * @code
     * const auto swatch = nkx::color_button(ctx, color);
     * nkx_context_menu(ctx, {150, 100}, swatch.bounds) {
     *     nkx_row(ctx, 25, 1) { if (nkx::menu_item(ctx, "Reset")) color = red; }
     * }
     * @endcode
     *
     * `size` is the menu's width and maximum height. Context menus are told apart by their order in the window,
     * so call them every frame in the same order. One popup per window at a time, as nkx::popup. Test it as a
     * named object or use nkx_context_menu: testing a temporary doesn't compile.
     *
     * @see nkx_context_menu, nkx::menu_item, nkx::close_menu
     */
    class [[nodiscard]] context_menu : public detail::scope_guard <detail::end_rule::if_open, detail::end_contextual> {
        public:
            /**
             * @brief Begins the context menu; it is open (tests true) while the menu is shown.
             * @param ctx The context.
             * @param size The menu's width and maximum height, in pixels.
             * @param trigger The area that opens the menu on a right-click, in screen coordinates (e.g. a widget's
             *        `bounds`).
             * @pre Inside a window, and a positive size. A debug build traps otherwise; a release build doesn't
             *      open the menu.
             */
            context_menu(context_ref ctx, nkx::size size, nkx::rect trigger)
                : scope_guard(ctx, begin_menu(ctx, trigger, size)) {
            }

        private:
            static bool begin_menu(context_ref ctx, struct nk_rect trigger, struct nk_vec2 size) {
                DEBUG_ENFORCE(ctx.native()->current != nullptr && "nkx::context_menu must be used inside a window");
                DEBUG_ENFORCE(size.x > 0 && size.y > 0 && "nkx::context_menu: the size must be positive");
                if (ctx.native()->current == nullptr || !(size.x > 0 && size.y > 0)) {
                    return false; // (a release build's misuse: the menu doesn't open)
                }
                return nk_contextual_begin(ctx.native(), 0, size, trigger) != 0;
            }
    };

    // =========================================================================
    // Tooltips
    // =========================================================================

    /// Which point of the tooltip is placed at the mouse (plus the offset), as Nuklear's nk_tooltip_pos.
    enum class tooltip_anchor {
        top_left      = NK_TOP_LEFT,      ///< The tooltip's top-left corner.
        top_center    = NK_TOP_CENTER,    ///< The middle of the tooltip's top edge.
        top_right     = NK_TOP_RIGHT,     ///< The tooltip's top-right corner.
        middle_left   = NK_MIDDLE_LEFT,   ///< The middle of the tooltip's left edge.
        middle_center = NK_MIDDLE_CENTER, ///< The tooltip's center.
        middle_right  = NK_MIDDLE_RIGHT,  ///< The middle of the tooltip's right edge.
        bottom_left   = NK_BOTTOM_LEFT,   ///< The tooltip's bottom-left corner.
        bottom_center = NK_BOTTOM_CENTER, ///< The middle of the tooltip's bottom edge.
        bottom_right  = NK_BOTTOM_RIGHT   ///< The tooltip's bottom-right corner.
    };

    /// Options of tooltips: `{.anchor = nkx::tooltip_anchor::bottom_center, .offset = nkx::point(0, -15)}`.
    struct tooltip_options {
        /// The point of the tooltip placed at the mouse; empty (the default): the style's setting
        /// (style.window.tooltip_origin).
        std::optional <tooltip_anchor> anchor{};
        /// The offset from the mouse, in pixels; empty (the default): the style's (style.window.tooltip_offset).
        nkx::optional<nkx::point> offset{};
    };

    namespace detail {
        /// The tooltip's anchor: the option's, or the style's.
        [[nodiscard]] inline nk_tooltip_pos tooltip_position(context_ref ctx, const tooltip_options& options) {
            return options.anchor ? static_cast <nk_tooltip_pos>(*options.anchor)
                                  : ctx.native()->style.window.tooltip_origin;
        }

        /// The tooltip's offset from the mouse: the option's, or the style's.
        [[nodiscard]] inline struct nk_vec2 tooltip_offset(context_ref ctx, const tooltip_options& options) {
            return options.offset ? *options.offset : nkx::point(ctx.native()->style.window.tooltip_offset);
        }
    }

    /**
     * @brief A tooltip with text at the mouse, for this frame: call it while the mouse is over something.
     *
     * @code
     * if (nkx::button(ctx, "Save").hovered) nkx::tooltip(ctx, "Saves ", file_name);
     * @endcode
     *
     * Text is joined as in nkx::label. It doesn't show while a menu or context menu is open.
     *
     * @param ctx The context.
     * @param options The anchor and offset.
     * @param args The pieces of text, at least one.
     * @pre Inside a window. A debug build traps otherwise; a release build shows no tooltip.
     */
    template<typename... Args>
        requires (sizeof...(Args) > 0)
    void tooltip(context_ref ctx, const tooltip_options& options, const Args&... args) {
        DEBUG_ENFORCE(ctx.native()->current != nullptr && "nkx::tooltip must be used inside a window");
        if (ctx.native()->current == nullptr) {
            return; // (a release build's misuse: no tooltip)
        }
        const auto text = detail::to_null_terminated(detail::to_text(args...));
        nk_tooltip_offset(ctx.native(), text.c_str(), detail::tooltip_position(ctx, options),
                          detail::tooltip_offset(ctx, options));
    }

    /**
     * @brief As above, with the default options.
     * @param ctx The context.
     * @param first The first piece of text.
     * @param rest The other pieces.
     */
    template<typename First, typename... Rest>
        requires (!std::same_as <std::remove_cvref_t <First>, tooltip_options>)
    void tooltip(context_ref ctx, const First& first, const Rest&... rest) {
        tooltip(ctx, tooltip_options{}, first, rest...);
    }

    /**
     * @brief A tooltip with any content, `width` pixels wide, for this frame: lay out rows inside it.
     *
     * @code
     * if (nkx::label(ctx, "Port").hovered) {
     *     nkx_tooltip_panel(ctx, 200) { nkx_row(ctx, 20, 1) { nkx::label(ctx, "TCP port, 1-65535"); } }
     * }
     * @endcode
     *
     * The panel opens only if no other popup of the window is in the way, as for nkx::tooltip. Test it as a named
     * object or use nkx_tooltip_panel: testing a temporary doesn't compile.
     *
     * @see nkx_tooltip_panel, nkx::tooltip
     */
    class [[nodiscard]] tooltip_panel : public detail::scope_guard <detail::end_rule::if_open, nk_tooltip_end> {
        public:
            /**
             * @brief Begins the tooltip; it is open (tests true) when it is shown.
             * @param ctx The context.
             * @param options The anchor and offset.
             * @param width The tooltip's width, in pixels.
             * @pre Inside a window, and a positive width. A debug build traps otherwise; a release build shows no
             *      tooltip.
             */
            tooltip_panel(context_ref ctx, const tooltip_options& options, float width)
                : scope_guard(ctx, begin_panel(ctx, options, width)) {
            }

            /**
             * @brief As above, with the default options.
             * @param ctx The context.
             * @param width The tooltip's width, in pixels.
             */
            tooltip_panel(context_ref ctx, float width)
                : tooltip_panel(ctx, tooltip_options{}, width) {
            }

        private:
            static bool begin_panel(context_ref ctx, const tooltip_options& options, float width) {
                DEBUG_ENFORCE(ctx.native()->current != nullptr && "nkx::tooltip_panel must be used inside a window");
                DEBUG_ENFORCE(width > 0 && "nkx::tooltip_panel: the width must be positive");
                if (ctx.native()->current == nullptr || !(width > 0)) {
                    return false; // (a release build's misuse: no tooltip)
                }
                return nk_tooltip_begin_offset(ctx.native(), width, detail::tooltip_position(ctx, options),
                                               detail::tooltip_offset(ctx, options)) != 0;
            }
    };
}

/**
 * @brief A popup inside the current window, shown while `open` is true. The body runs only while it is shown; an
 * `else` after the block doesn't compile.
 *
 * Forms (`open` = bool& you set to show it; `bounds` = {x, y, w, h} relative to the window's content):
 * - `nkx_popup(ctx, open, title, bounds)`            a plain bordered box
 * - `nkx_popup(ctx, options, open, title, bounds)`   nkx::popup_options{.flags = ..., .fit_height = true}
 *
 * Clear `open` to close it (its close button clears it too). A window shows one popup at a time: if another is
 * open, the popup isn't shown and `open` is cleared.
 * @code
 * nkx_popup(ctx, {.flags = nkx::popup_flags::title | nkx::popup_flags::closable}, app.show_about, "About",
 *           {20, 100, 300, 190}) {
 *     nkx_row(ctx, 20, 1) { nkx::label(ctx, "Version 1.0"); }
 * }
 * @endcode
 * @see nkx::popup
 */
#define nkx_popup(...) \
    NKX_SCOPE_IF_OPEN(::nkx::popup, nkx_popup_, __VA_ARGS__)

/**
 * @brief A right-click menu, opening on a right-click inside `trigger`. The body runs only while it is open; an
 * `else` after the block doesn't compile.
 *
 * Form: `nkx_context_menu(ctx, size, trigger)`, where `trigger` is the area to right-click (any rectangle, often a
 * widget's `.bounds`) and `size` is {width, max_height} of the menu in pixels. Clicking an nkx::menu_item inside
 * closes it.
 * @code
 * const auto swatch = nkx::color_button(ctx, color);
 * nkx_context_menu(ctx, {150, 100}, swatch.bounds) {
 *     nkx_row(ctx, 25, 1) { if (nkx::menu_item(ctx, "Reset")) color = red; }
 * }
 * @endcode
 * @see nkx::context_menu
 */
#define nkx_context_menu(...) \
    NKX_SCOPE_IF_OPEN(::nkx::context_menu, nkx_context_menu_, __VA_ARGS__)

/**
 * @brief A tooltip with any content (rows of widgets), shown this frame. The body runs only if it is shown.
 *
 * Forms (`width` in pixels, float):
 * - `nkx_tooltip_panel(ctx, width)`
 * - `nkx_tooltip_panel(ctx, options, width)`   nkx::tooltip_options{.anchor = ..., .offset = ...}
 * @code
 * if (nkx::label(ctx, "Hover me").hovered) {
 *     nkx_tooltip_panel(ctx, 200) { nkx_row(ctx, 20, 1) { nkx::label(ctx, "Line 1"); } }
 * }
 * @endcode
 * @see nkx::tooltip_panel, nkx::tooltip (a text-only tooltip)
 */
#define nkx_tooltip_panel(...) \
    NKX_SCOPE_IF_OPEN(::nkx::tooltip_panel, nkx_tooltip_panel_, __VA_ARGS__)
