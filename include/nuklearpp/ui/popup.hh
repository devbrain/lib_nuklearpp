#pragma once

/**
 * @file popup.hh
 * @brief Application popups: windows of the popup layer with the application's widgets, unclipped by the window
 * that opens them (docs/design/toolkit.md §5.1)
 *
 * A window opens the popup; its content is a block at the frame's top level, after the windows:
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
 * opened after it. A modal coming up closes the popups open before it; those opened in a modal close with it.
 */

#include <nuklearpp/geometry.hh>
#include <nuklearpp/ui/context.hh>

#include <nuklearpp_ui_export.h>

#include <string_view>

namespace nkx::ui {
    /// Opens popup `name` below `anchor` (a screen rectangle: the control that opens it)
    NKX_UI_EXPORT void open_popup(context& ui, std::string_view name, nkx::rect anchor);

    /// Closes popup `name` and those opened after it
    NKX_UI_EXPORT void close_popup(context& ui, std::string_view name);

    [[nodiscard]] NKX_UI_EXPORT bool is_popup_open(const context& ui, std::string_view name);

    /// nkx_ui_popup's scope
    class NKX_UI_EXPORT [[nodiscard]] popup {
        public:
            popup(context& ui, std::string_view name, nkx::size size);
            ~popup();
            popup(const popup&) = delete;
            popup& operator=(const popup&) = delete;

            /// Rejects testing a temporary: in `if (Scope(...))` the scope would end before its body runs.
            /// Name it instead: `if (auto s = Scope(...))` (the macros do).
            explicit operator bool() const&& noexcept = delete;
            explicit operator bool() const & noexcept { return m_shown; }

        private:
            context& m_ui;
            bool m_begun{false};
            bool m_shown{false};
    };
}

/**
 * @brief An application popup's content, while it is open: a window of its own of `size`, below its anchor,
 * kept on top. At the frame's top level, not inside a window.
 *
 * Form: `nkx_ui_popup(ui, "colors", {220, 260}) { ...widgets... }`
 */
#define nkx_ui_popup(toolkit, name, ...) \
    NKX_SCOPE_IF_OPEN(::nkx::ui::popup, nkx_ui_popup_, toolkit, name, __VA_ARGS__)
