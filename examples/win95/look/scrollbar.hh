#pragma once

/**
 * @file scrollbar.hh
 * @brief Windows 95's scroll bar: two raised arrow buttons (Marlett's arrows), a track of the face dithered with
 * white, and a raised thumb as long as the page is of the whole
 *
 * Arrows scroll a line and repeat while held; the track pages; the thumb drags, the position following it (as list
 * views track it). Nothing to scroll: grayed arrows, no thumb.
 */

#include "look/paint.hh"

namespace win95::look {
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
            [[nodiscard]] bool enabled() const noexcept { return m_maximum > m_minimum; }

            /// The bar's thickness (ScrollWidth)
            static constexpr int thickness = 16;

            /// Handles the mouse for the bar at `r` (screen coordinates); true if the position changed
            bool update(irect r, struct nk_vec2 mouse, bool pressed, bool down);

            void paint(const nkx::canvas& c, const theme& t, irect r) const;

        private:
            enum class hold : std::uint8_t { none, back, forward, page_back, page_forward, thumb };

            [[nodiscard]] int length(irect r) const noexcept;
            [[nodiscard]] int along(irect r, struct nk_vec2 p) const noexcept;
            [[nodiscard]] bool has_thumb(irect r) const noexcept; ///< enabled, and long enough for one
            [[nodiscard]] int thumb_length(irect r) const noexcept;  ///< 0 without one
            [[nodiscard]] int thumb_offset(irect r) const noexcept; ///< from the bar's start
            [[nodiscard]] int position_for_thumb(irect r, int offset) const noexcept;
            void step(hold h) noexcept;

            orientation m_orientation;
            int m_minimum{0};
            int m_maximum{0};
            int m_page{1};
            int m_line{1};
            int m_position{0};
            hold m_hold{hold::none};
            bool m_inside{false};
            int m_repeat{0};
            int m_drag_offset{0};
    };
}
