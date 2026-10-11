#pragma once

/**
 * @file popup.hh
 * @brief Application popups: windows of the toolkit's popup layer holding the application's widgets, unclipped by
 * the window that opens them.
 *
 * Nuklear windows don't nest and Nuklear's own popups are clipped to their window, so a window only opens the popup
 * (open_popup(), with an anchor rectangle), and the popup's content is a block of its own at the frame's top level,
 * after the windows. The block runs only while the popup is open; state made in it is kept for the popup's own
 * window. A popup opened from a popup is another block, after its parent's.
 * @code
 * nkx_ui_frame(ui) {
 *     nkx_window(ui, "Editor", ...) {
 *         if (auto b = nkx::ui::button(ui, "&Color...")) nkx::ui::open_popup(ui, "colors", b.bounds);
 *     }
 *     nkx_ui_popup(ui, "colors", {220, 260}) {
 *         nkx::color_picker(ui, color);
 *         if (nkx::ui::button(ui, "OK")) nkx::ui::close_popup(ui, "colors");
 *     }
 * }
 * @endcode
 * A press outside every open popup closes them (the press reaches nothing else); a press in one closes those
 * opened after it; Escape closes the last one. A modal coming up closes the popups open before it; those opened in a
 * modal close with it.
 */

#include <nuklearpp/geometry.hh>
#include <nuklearpp/ui/context.hh>

#include <nuklearpp_ui_export.h>

#include <string_view>

namespace nkx::ui {
    /**
     * @brief Opens a popup below an anchor; its nkx_ui_popup block runs from then on until it closes.
     *
     * The popup goes below the anchor, or above it when it doesn't fit below, moved to stay in the viewport.
     * Opening a popup that is already open only moves its anchor.
     *
     * @param ui The toolkit context.
     * @param name The popup's name (application-wide).
     * @param anchor The control that opens it (screen coordinates).
     */
    NKX_UI_EXPORT void open_popup(context& ui, std::string_view name, nkx::rect anchor);

    /**
     * @brief Closes a popup and those opened after it; nothing if it isn't open.
     * @param ui The toolkit context.
     * @param name The popup's name.
     */
    NKX_UI_EXPORT void close_popup(context& ui, std::string_view name);

    /**
     * @brief Whether a popup is open.
     * @param ui The toolkit context.
     * @param name The popup's name.
     * @return True between open_popup() and its closing.
     */
    [[nodiscard]] NKX_UI_EXPORT bool is_popup_open(const context& ui, std::string_view name);

    /**
     * @brief nkx_ui_popup's scope: the popup's window is begun when made, if the popup is open, and ended when
     * destroyed; it tests true while its content is to be built.
     *
     * Use it at the frame's top level, not inside a window (a debug check fails otherwise, and in release builds
     * nothing is built).
     */
    class NKX_UI_EXPORT [[nodiscard]] popup {
        public:
            /**
             * @brief Begins the popup's window, if it is open.
             * @param ui The toolkit context.
             * @param name The popup's name, as given to open_popup().
             * @param size The popup's size (pixels).
             */
            popup(context& ui, std::string_view name, nkx::size size);
            /// Ends the popup's window.
            ~popup();
            popup(const popup&) = delete;
            popup& operator=(const popup&) = delete;

            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            /// True while the popup's content is to be built.
            explicit operator bool() const & noexcept { return m_shown; }

        private:
            context& m_ui;
            bool m_begun{false};
            bool m_shown{false};
    };
}

/**
 * @brief An application popup's content, while it is open: a window of its own of the given size, below its anchor
 * (see nkx::ui::open_popup()), kept above the windows and modals. Use it at the frame's top level, not inside a
 * window.
 *
 * @code
 * nkx_ui_popup(ui, "colors", {220, 260}) { ...widgets... }
 * @endcode
 */
#define nkx_ui_popup(toolkit, name, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::popup, nkx_ui_popup_, toolkit, name, __VA_ARGS__)
