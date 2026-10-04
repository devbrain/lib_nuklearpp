//
// Created by igor on 04/10/2026.
//

#pragma once

#include <optional>
#include <string_view>
#include <type_traits>

#include <failsafe/enforce.hh>
#include <nuklearpp/context.hh>
#include <nuklearpp/detail/macros.hh>
#include <nuklearpp/detail/flags.hh>
#include <nuklearpp/detail/geometry.hh>
#include <nuklearpp/detail/scope_guard.hh>
#include <nuklearpp/detail/string.hh>
#include <nuklearpp/label.hh>
#include <nuklearpp/layout.hh>

namespace nk {
    // =========================================================================
    // nk::popup
    // =========================================================================

    /// Popup flags: the subset of window flags that is meaningful for a popup (it always has a border)
    enum class popup_flags : nk_flags {
        title            = NK_WINDOW_TITLE,           ///< Shows the title in a header
        closable         = NK_WINDOW_CLOSABLE,        ///< Adds a close button to the header
        no_scrollbar     = NK_WINDOW_NO_SCROLLBAR,    ///< Removes the scrollbar
        scroll_auto_hide = NK_WINDOW_SCROLL_AUTO_HIDE ///< Hides the scrollbar after a period of inactivity
    };

    NK_DECLARE_FLAGS(popup_flags);

    /// Options of nk::popup: `nk_popup(ctx, {.flags = nk::popup_flags::title, .fit_height = true}, open, "About", rect)`
    struct popup_options {
        nk::flags <popup_flags> flags{}; ///< default: a plain bordered box
        bool fit_height = false;         ///< shrink the height to the content (Nuklear's dynamic popup)
    };

    /**
     * @brief A popup window over the current window, shown while `open` is true.
     *
     * @code
     * nk_popup(ctx, app.show_error, "Error", {20, 100, 220, 90}) {
     *     nk_row(ctx, 25, 1) { nk::label(ctx, "A terrible error has occurred"); }
     *     nk_row(ctx, 25, 2) {
     *         if (nk::button(ctx, "OK")) app.show_error = false;   // closes it
     *     }
     * }
     * @endcode
     *
     * - `open` is the state: nothing is drawn while it is false. Setting it to false (inside the popup or
     *   elsewhere) closes the popup; when the popup is closed otherwise (its close button, nk::menu_close inside
     *   it), `open` becomes false. Nuklear itself would show the popup again on the next begin.
     * - The popup blocks its window: the window and its parents take no input while it is open.
     * - `bounds` is relative to the window's content area. The title is the popup's identity (unique in the
     *   window, stable between frames) and is shown only with popup_flags::title.
     * - A window shows one popup at a time (menus, context menus and tooltips included): a popup requested while
     *   another is open isn't shown, and its `open` is set back to false.
     */
    class [[nodiscard]] popup {
        public:
            template<detail::text_like Title>
            popup(context_ref ctx, const popup_options& options, bool& open, const Title& title, detail::any_rect bounds)
                : m_ctx(ctx),
                  m_open(open),
                  m_shown(begin_popup(ctx, options, open, detail::to_nk_text(title).view(), bounds.value)) {
            }

            /// Flags last, as for nk::window: `nk_popup(ctx, open, "About", rect, nk::popup_flags::title)`
            template<detail::text_like Title>
            popup(context_ref ctx, bool& open, const Title& title, detail::any_rect bounds,
                  flags <popup_flags> pflags = {})
                : popup(ctx, popup_options{.flags = pflags}, open, title, bounds) {
            }

            ~popup() {
                if (m_shown) {
                    nk_context* native = m_ctx.native();
                    if (!m_open) {
                        nk_popup_close(native); // unblock the window now; not beginning it again keeps it closed
                    } else if ((native->current->flags & NK_WINDOW_HIDDEN) != 0) {
                        m_open = false; // closed from inside (nk::menu_close, nk_popup_close): keep it closed
                    }
                    nk_popup_end(native);
                }
            }

            popup(const popup&) = delete;
            popup& operator =(const popup&) = delete;

            /// Rejects testing a temporary: the popup would end before its body runs
            explicit operator bool() && noexcept = delete;

            explicit operator bool() const & noexcept {
                return m_shown;
            }

            /// The scroll offset of the popup's content (the popup must be shown)
            [[nodiscard]] nk_scroll scroll() const {
                DEBUG_ENFORCE(m_shown && "nk::popup::scroll: the popup isn't shown");
                nk_scroll offset{};
                nk_popup_get_scroll(m_ctx.native(), &offset.x, &offset.y);
                return offset;
            }

            /// Scrolls the popup's content (the popup must be shown)
            void set_scroll(nk_scroll offset) const {
                DEBUG_ENFORCE(m_shown && "nk::popup::set_scroll: the popup isn't shown");
                nk_popup_set_scroll(m_ctx.native(), offset.x, offset.y);
            }

        private:
            static bool begin_popup(context_ref ctx, const popup_options& options, bool& open, std::string_view title,
                                    struct nk_rect bounds) {
                DEBUG_ENFORCE(ctx.native()->current != nullptr && "nk::popup must be used inside a window");
                DEBUG_ENFORCE(!title.empty() && "nk::popup: the title identifies the popup; it must not be empty");
                DEBUG_ENFORCE(bounds.w > 0 && bounds.h > 0 && "nk::popup: the size must be positive");
                if (!open) {
                    return false;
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

    namespace detail {
        inline void check_in_popup(context_ref ctx) {
            DEBUG_ENFORCE(ctx.native()->current != nullptr && ctx.native()->current->layout != nullptr &&
                          (static_cast<nk_flags>(ctx.native()->current->layout->type) & static_cast<nk_flags>(NK_PANEL_SET_POPUP)) != 0 &&
                          "nk::popup_scroll / nk::set_popup_scroll must be used inside a popup");
        }
    }

    /// The scroll offset of the popup being built, for use inside an nk_popup block (or nk::popup::scroll)
    [[nodiscard]] inline nk_scroll popup_scroll(context_ref ctx) {
        detail::check_in_popup(ctx);
        nk_scroll offset{};
        nk_popup_get_scroll(ctx.native(), &offset.x, &offset.y);
        return offset;
    }

    /// Scrolls the popup being built, from inside an nk_popup block (or nk::popup::set_scroll)
    inline void set_popup_scroll(context_ref ctx, nk_scroll offset) {
        detail::check_in_popup(ctx);
        nk_popup_set_scroll(ctx.native(), offset.x, offset.y);
    }

    // =========================================================================
    // nk::context_menu
    // =========================================================================

    /**
     * @brief A context menu: opens on a right-click inside `trigger`, with nk::menu_item rows; closes when an item
     * is clicked, on a click outside it, or with nk::menu_close.
     *
     * @code
     * const auto swatch = nk::color_button(ctx, color);
     * nk_context_menu(ctx, swatch.bounds, {150, 100}) {
     *     nk_row(ctx, 25, 1) { if (nk::menu_item(ctx, "Reset")) color = red; }
     * }
     * @endcode
     *
     * `size` is the menu's width and maximum height. Context menus are told apart by their order in the window,
     * so call them every frame in the same order. One popup per window at a time, as nk::popup.
     */
    class [[nodiscard]] context_menu : public detail::scope_guard <detail::end_rule::if_open, nk_contextual_end> {
        public:
            context_menu(context_ref ctx, detail::any_rect trigger, detail::any_size size)
                : scope_guard(ctx, begin_menu(ctx, trigger.value, size.value)) {
            }

        private:
            static bool begin_menu(context_ref ctx, struct nk_rect trigger, struct nk_vec2 size) {
                DEBUG_ENFORCE(ctx.native()->current != nullptr && "nk::context_menu must be used inside a window");
                DEBUG_ENFORCE(size.x > 0 && size.y > 0 && "nk::context_menu: the size must be positive");
                return nk_contextual_begin(ctx.native(), 0, size, trigger) != 0;
            }
    };

    // =========================================================================
    // Tooltips
    // =========================================================================

    /// Where a tooltip sits relative to the mouse
    enum class tooltip_anchor {
        top_left      = NK_TOP_LEFT,
        top_center    = NK_TOP_CENTER,
        top_right     = NK_TOP_RIGHT,
        middle_left   = NK_MIDDLE_LEFT,
        middle_center = NK_MIDDLE_CENTER,
        middle_right  = NK_MIDDLE_RIGHT,
        bottom_left   = NK_BOTTOM_LEFT,
        bottom_center = NK_BOTTOM_CENTER,
        bottom_right  = NK_BOTTOM_RIGHT
    };

    /// Options of tooltips: `{.anchor = nk::tooltip_anchor::bottom_center, .offset = nk_vec2(0, -15)}`
    struct tooltip_options {
        std::optional <tooltip_anchor> anchor{};   ///< default: the style's (style.window.tooltip_origin)
        std::optional <struct nk_vec2> offset{};   ///< default: the style's (style.window.tooltip_offset)
    };

    namespace detail {
        [[nodiscard]] inline nk_tooltip_pos tooltip_position(context_ref ctx, const tooltip_options& options) {
            return options.anchor ? static_cast <nk_tooltip_pos>(*options.anchor)
                                  : ctx.native()->style.window.tooltip_origin;
        }

        [[nodiscard]] inline struct nk_vec2 tooltip_offset(context_ref ctx, const tooltip_options& options) {
            return options.offset ? *options.offset : ctx.native()->style.window.tooltip_offset;
        }
    }

    /**
     * @brief A tooltip with text at the mouse, for this frame: call it while the mouse is over something.
     *
     * @code
     * if (nk::button(ctx, "Save").hovered) nk::tooltip(ctx, "Saves ", file_name);
     * @endcode
     *
     * Text is joined as in nk::label. It doesn't show while a menu or context menu is open.
     */
    template<typename... Args>
        requires (sizeof...(Args) > 0)
    void tooltip(context_ref ctx, const tooltip_options& options, const Args&... args) {
        DEBUG_ENFORCE(ctx.native()->current != nullptr && "nk::tooltip must be used inside a window");
        const auto text = detail::to_null_terminated(detail::to_text(args...));
        nk_tooltip_offset(ctx.native(), text.c_str(), detail::tooltip_position(ctx, options),
                          detail::tooltip_offset(ctx, options));
    }

    /// nk::tooltip with the default options
    template<typename First, typename... Rest>
        requires (!std::same_as <std::remove_cvref_t <First>, tooltip_options>)
    void tooltip(context_ref ctx, const First& first, const Rest&... rest) {
        tooltip(ctx, tooltip_options{}, first, rest...);
    }

    /**
     * @brief A tooltip with any content, `width` pixels wide, for this frame: lay out rows inside it.
     *
     * @code
     * if (nk::label(ctx, "Port").hovered) {
     *     nk_tooltip_panel(ctx, 200) { nk_row(ctx, 20, 1) { nk::label(ctx, "TCP port, 1-65535"); } }
     * }
     * @endcode
     */
    class [[nodiscard]] tooltip_panel : public detail::scope_guard <detail::end_rule::if_open, nk_tooltip_end> {
        public:
            tooltip_panel(context_ref ctx, const tooltip_options& options, float width)
                : scope_guard(ctx, begin_panel(ctx, options, width)) {
            }

            tooltip_panel(context_ref ctx, float width)
                : tooltip_panel(ctx, tooltip_options{}, width) {
            }

        private:
            static bool begin_panel(context_ref ctx, const tooltip_options& options, float width) {
                DEBUG_ENFORCE(ctx.native()->current != nullptr && "nk::tooltip_panel must be used inside a window");
                DEBUG_ENFORCE(width > 0 && "nk::tooltip_panel: the width must be positive");
                return nk_tooltip_begin_offset(ctx.native(), width, detail::tooltip_position(ctx, options),
                                               detail::tooltip_offset(ctx, options)) != 0;
            }
    };
}

/**
 * @brief `nk_popup(ctx, [options,] open, title, {x, y, w, h}) { content }`: a popup shown while `open` is true
 * (see nk::popup). An `else` after the block is a compile error.
 */
#define nk_popup(...) \
    NUKLEARPP_SCOPE_IF_OPEN(::nk::popup, nk_popup_, __VA_ARGS__)

/**
 * @brief `nk_context_menu(ctx, trigger, {w, h}) { rows of nk::menu_item }`: a right-click menu (see nk::context_menu).
 */
#define nk_context_menu(...) \
    NUKLEARPP_SCOPE_IF_OPEN(::nk::context_menu, nk_context_menu_, __VA_ARGS__)

/**
 * @brief `nk_tooltip_panel(ctx, [options,] width) { rows }`: a tooltip with any content (see nk::tooltip_panel).
 */
#define nk_tooltip_panel(...) \
    NUKLEARPP_SCOPE_IF_OPEN(::nk::tooltip_panel, nk_tooltip_panel_, __VA_ARGS__)
