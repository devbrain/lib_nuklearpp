#pragma once

/**
 * @file window_look.hh
 * @brief Windows 95's frames for the toolkit's framed windows: the raised edge, a sizing border, the caption
 * (its small icon, the bold title, Marlett's caption buttons), and the drag outline
 *
 * Measured on Windows 95 (docs/design/win95_shell.md §6): a sizable window's frame is 4 pixels (the raised edge and
 * 2 of the border color), a dialog's or a fixed window's 3 (the edge and 1); the caption is CaptionHeight (18) high,
 * its buttons 16 x 14, 2 pixels from its top, minimize and maximize side by side, close 2 pixels apart and 2 from
 * the right; the icon is 16 x 16 at 2, 1, the title 2 pixels after it (or after the caption's left).
 *
 * An MDI child (toolkit.md §27.6): minimized, a 160 x 24 bar (SM_CXMINIMIZED, SM_CYMINIMIZED) along the area's
 * bottom, a fixed frame around a caption with its icon, title, and restore, maximize and close buttons; maximized,
 * its icon at its parent's menu bar's left and its minimize, restore and close buttons at the bar's right.
 */

#include "look/theme.hh"

#include <nuklearpp/ui/window.hh>

namespace win95::look {
    class window_look final : public nkx::ui::window_painter {
        public:
            explicit window_look(const theme& t)
                : m_theme(&t) {
            }

            [[nodiscard]] nkx::ui::frame_layout lay_out(const nkx::ui::frame_view& v,
                                                         const nkx::ui::resolved_theme& t) const override;
            void frame(const nkx::canvas& c, const nkx::ui::frame_view& v, const nkx::ui::frame_layout& l,
                       const nkx::ui::resolved_theme& t) const override;
            [[nodiscard]] nkx::ui::frame_layout lay_out_icon(const nkx::ui::frame_view& v,
                                                             const nkx::ui::resolved_theme& t) const override;
            void icon(const nkx::canvas& c, const nkx::ui::frame_view& v, const nkx::ui::frame_layout& l,
                      const nkx::ui::resolved_theme& t) const override;
            [[nodiscard]] nkx::ui::frame_layout lay_out_bar_controls(const nkx::ui::frame_view& v,
                                                                     const nkx::ui::resolved_theme& t) const override;
            void bar_controls(const nkx::canvas& c, const nkx::ui::frame_view& v, const nkx::ui::frame_layout& l,
                              const nkx::ui::resolved_theme& t) const override;
            void outline(const nkx::canvas& c, struct nk_rect bounds, const nkx::ui::resolved_theme& t) const override;
            /// A minimized child's bar: 160 x 24, side by side
            [[nodiscard]] nkx::ui::icon_slot_metrics icon_slots(const nkx::ui::resolved_theme& t) const override;

            /// The frame's thickness for a view: 4 sizable, 3 fixed
            [[nodiscard]] static int frame_width(const nkx::ui::frame_view& v) noexcept;

        private:
            const theme* m_theme;
    };
}
