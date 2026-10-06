#pragma once

/**
 * @file scrollbar.hh
 * @brief Windows 3.1's scroll bar look, for the toolkit's scroll bars (nkx::ui::scrollbar_state): two arrow buttons
 * (the display driver's 17x17 bitmaps), a track in the scroll bar color inside a black outline, and a thumb drawn
 * as a blank raised button, square, overlapping the arrows' black edges
 *
 * Nothing to scroll: inactive arrows, no thumb. Program Manager's bars move on the thumb's release
 * (scrollbar_options::live_thumb off).
 */

#include "look/paint.hh"

#include <nuklearpp/ui/scrollbar.hh>

namespace win311::wm {
    using look::irect;

    class scrollbar_look final : public nkx::ui::scrollbar_painter {
        public:
            explicit scrollbar_look(const look::theme& t)
                : m_theme(&t) {
            }

            /// The bar's thickness: the arrow bitmaps' size
            static constexpr int thickness = 17;
            static constexpr nkx::ui::scrollbar_metrics metrics_31{.thickness = thickness,
                                                                         .thumb_length = thickness,
                                                                         .min_thumb = thickness,
                                                                         .overlap = 1};

            [[nodiscard]] nkx::ui::scrollbar_metrics metrics(const nkx::ui::resolved_theme& theme) const override;
            void paint(const nkx::canvas& c, const nkx::ui::scrollbar_view& v,
                       const nkx::ui::resolved_theme& theme) const override;
            /// The corner between two bars: the button face
            void corner(const nkx::canvas& c, struct nk_rect bounds, const nkx::ui::resolved_theme& theme) const override;

        private:
            const look::theme* m_theme;
    };

    /// Windows 3.1's scroll bar metrics
    inline constexpr nkx::ui::scrollbar_metrics scroll_metrics = scrollbar_look::metrics_31;

    /// Program Manager's and the dialogs' bars: the position follows the thumb on its release
    inline constexpr nkx::ui::scrollbar_options scroll_options{.live_thumb = false};

    /// Paints `state`'s bar at `r` in Windows 3.1's look (for painting outside the toolkit's widgets)
    void paint_scrollbar(const nkx::canvas& c, const look::theme& t, const nkx::ui::scrollbar_state& state, irect r);
}
