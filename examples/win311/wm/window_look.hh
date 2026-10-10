#pragma once

/**
 * @file window_look.hh
 * @brief Windows 3.1's frames for the toolkit's framed windows: top-level windows (wm::paint_frame) and dialogs
 * (wm::paint_dialog_frame), with their VGA metrics, and the halftone outline of a move or size
 */

#include "wm/frame.hh"

#include <nuklearpp/ui/window.hh>

namespace win311::wm {
    class window_look final : public nkx::ui::window_painter {
        public:
            window_look(const look::theme& t, const metrics& m)
                : m_theme(&t),
                  m_metrics(m) {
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
            /// Icon slots: IconSpacing by IconVerticalSpacing, the icon 32 pixels (2 in from its place)
            [[nodiscard]] nkx::ui::icon_slot_metrics icon_slots(const nkx::ui::resolved_theme& t) const override;

            /// The frame style and metrics a view has (a fixed frame is one pixel)
            [[nodiscard]] static frame_style style_of(const nkx::ui::frame_view& v);
            [[nodiscard]] static metrics metrics_of(const nkx::ui::frame_view& v, const metrics& base);
            /// lay_out's frame (the toolkit hit-tests it): Windows 3.1's geometry with `base` metrics
            [[nodiscard]] static nkx::ui::frame_layout frame_layout_of(const nkx::ui::frame_view& v, const metrics& base);

        private:
            const look::theme* m_theme;
            metrics m_metrics;
    };
}
