#pragma once

/**
 * @file scrollbar.hh
 * @brief Windows 3.1's scroll bar: two arrow buttons (the display driver's 17x17 bitmaps), a track in the scroll
 * bar color inside a black outline, and a thumb drawn as a blank raised button
 *
 * Arrows scroll a line and repeat while held; the track pages; the thumb drags (the position follows on release,
 * as Program Manager does). Nothing to scroll: inactive arrows, no thumb.
 */

#include "look/paint.hh"

namespace win311::wm {
    using look::irect;

    class scrollbar {
        public:
            enum class orientation : std::uint8_t { vertical, horizontal };

            explicit scrollbar(orientation o = orientation::vertical)
                : m_orientation(o) {
            }

            /// The range of positions [minimum, maximum] (maximum = minimum: nothing to scroll), the page size and
            /// the scroll a line moves
            void set_range(int minimum, int maximum, int page, int line);

            [[nodiscard]] int position() const noexcept { return m_position; }
            void set_position(int p) noexcept;
            /// Scrolls `n` lines (negative: back), as the arrows do
            void scroll_lines(int n) noexcept { set_position(m_position + n * m_line); }
            [[nodiscard]] bool enabled() const noexcept { return m_maximum > m_minimum; }

            /// The bar's thickness: the arrow bitmaps' size
            static constexpr int thickness = 17;

            /// Handles the mouse for the bar at `r` (screen coordinates); returns true if the position changed
            bool update(irect r, struct nk_vec2 mouse, bool pressed, bool down);

            /// The thumb's offset from the start of the bar at `r`: from `thickness - 1` to `length - 2 * thickness + 1`
            /// (it overlaps the arrows' black edges)
            [[nodiscard]] int thumb_offset(irect r) const noexcept;

            /// True while a press that started on the bar is held
            [[nodiscard]] bool captured() const noexcept { return m_hold != hold::none; }

            void paint(const nkx::canvas& c, const look::theme& t, irect r) const;

        private:
            enum class hold : std::uint8_t { none, back, forward, page_back, page_forward, thumb };

            [[nodiscard]] int length(irect r) const noexcept;
            [[nodiscard]] int along(irect r, struct nk_vec2 p) const noexcept; ///< from the bar's start
            [[nodiscard]] int thumb_track(irect r) const noexcept;              ///< the thumb offsets' span
            [[nodiscard]] int position_for_thumb(irect r, int offset) const noexcept;

            orientation m_orientation;
            int m_minimum{0};
            int m_maximum{0};
            int m_page{1};
            int m_line{1};
            int m_position{0};
            hold m_hold{hold::none};
            bool m_inside{false};      ///< the held arrow or track part is under the mouse
            int m_repeat{0};           ///< frames until the next repeat
            int m_drag_offset{0};      ///< the mouse's offset into the thumb
            int m_thumb_at{0};         ///< the dragged thumb's offset from the bar's start
    };
}
