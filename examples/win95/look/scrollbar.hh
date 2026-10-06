#pragma once

/**
 * @file scrollbar.hh
 * @brief Windows 95's scroll bar look, for the toolkit's scroll bars (nkx::ui::scrollbar_state): two raised arrow
 * buttons (Marlett's arrows), a track of the face dithered with white, and a raised thumb as long as the page is of
 * the whole
 *
 * Nothing to scroll: grayed arrows, no thumb. List views track the thumb live.
 */

#include "look/paint.hh"

#include <nuklearpp/ui/scrollbar.hh>

namespace win95::look {
    class scrollbar_look final : public nkx::ui::scrollbar_painter {
        public:
            explicit scrollbar_look(const theme& t)
                : m_theme(&t) {
            }

            /// The bar's thickness (ScrollWidth)
            static constexpr int thickness = 16;

            [[nodiscard]] nkx::ui::scrollbar_metrics metrics(const nkx::ui::resolved_theme& theme) const override;
            void paint(const nkx::canvas& c, const nkx::ui::scrollbar_view& v,
                       const nkx::ui::resolved_theme& theme) const override;

        private:
            const theme* m_theme;
    };

    /// Windows 95's scroll bar metrics: a proportional thumb, 8 pixels at least
    inline constexpr nkx::ui::scrollbar_metrics scroll_metrics{.thickness = scrollbar_look::thickness,
                                                               .thumb_length = 0,
                                                               .min_thumb = 8,
                                                               .overlap = 0};
}
