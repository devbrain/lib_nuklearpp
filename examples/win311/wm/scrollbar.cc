/**
 * @file scrollbar.cc
 * @brief Windows 3.1's scroll bar
 */

#include "wm/scrollbar.hh"

#include <algorithm>

namespace win311::wm {
    namespace {
        constexpr int first_repeat = 12; ///< frames before a held arrow repeats
        constexpr int next_repeat = 3;
        /// The thumb's first offset: it overlaps the back arrow's black edge, and (at the end) the forward one's
        constexpr int first_thumb = scrollbar::thickness - 1;

        /// A blank raised button the size of `r`: the scroll arrows' look without the arrow
        void raised_box(const nkx::canvas& c, const look::theme& t, irect r) {
            using res::sys_color;
            look::fill(c, r.inset(1), t.color(sys_color::btn_face));
            look::outline(c, r, t.color(sys_color::window_frame));
            look::fill(c, {r.x + 1, r.y + 1, r.w - 3, 1}, t.color(sys_color::btn_highlight));
            look::fill(c, {r.x + 1, r.y + 2, 1, r.h - 4}, t.color(sys_color::btn_highlight));
            look::fill(c, {r.right() - 3, r.y + 2, 2, r.h - 3}, t.color(sys_color::btn_shadow));
            // The shadow's upper row leaves the highlight's last pixel, as the arrow bitmaps do
            look::fill(c, {r.x + 2, r.bottom() - 3, r.w - 3, 1}, t.color(sys_color::btn_shadow));
            look::fill(c, {r.x + 1, r.bottom() - 2, r.w - 2, 1}, t.color(sys_color::btn_shadow));
            look::fill(c, {r.right() - 2, r.y + 1, 1, 1}, t.color(sys_color::btn_shadow));
        }
    }

    void scrollbar::set_range(int minimum, int maximum, int page, int line) {
        m_minimum = minimum;
        m_maximum = std::max(minimum, maximum);
        m_page = std::max(1, page);
        m_line = std::max(1, line);
        set_position(m_position);
    }

    void scrollbar::set_position(int p) noexcept { m_position = std::clamp(p, m_minimum, m_maximum); }

    int scrollbar::length(irect r) const noexcept { return m_orientation == orientation::vertical ? r.h : r.w; }

    int scrollbar::thumb_track(irect r) const noexcept {
        // From the first offset to the last, where the thumb's far edge is the forward arrow's black edge
        return length(r) - 3 * thickness + 2;
    }

    int scrollbar::along(irect r, struct nk_vec2 p) const noexcept {
        return m_orientation == orientation::vertical ? static_cast<int>(p.y) - r.y : static_cast<int>(p.x) - r.x;
    }

    int scrollbar::thumb_offset(irect r) const noexcept {
        const int track = thumb_track(r);
        if (m_maximum == m_minimum || track <= 0) {
            return first_thumb;
        }
        return first_thumb + static_cast<int>(static_cast<long>(m_position - m_minimum) * track / (m_maximum - m_minimum));
    }

    int scrollbar::position_for_thumb(irect r, int offset) const noexcept {
        const int track = thumb_track(r);
        if (track <= 0) {
            return m_minimum;
        }
        const int at = std::clamp(offset - first_thumb, 0, track);
        return m_minimum + static_cast<int>((static_cast<long>(at) * (m_maximum - m_minimum) + track / 2) / track);
    }

    bool scrollbar::update(irect r, struct nk_vec2 mouse, bool pressed, bool down) {
        const int before = m_position;
        const int a = along(r, mouse);
        const int len = length(r);
        if (pressed && r.contains(mouse) && enabled()) {
            const int thumb = thumb_offset(r);
            m_hold = a < thickness                  ? hold::back
                   : a >= len - thickness           ? hold::forward
                   : a < thumb                      ? hold::page_back
                   : a >= thumb + thickness         ? hold::page_forward
                                                    : hold::thumb;
            m_inside = true;
            m_repeat = first_repeat;
            m_drag_offset = a - thumb;
            m_thumb_at = thumb;
            switch (m_hold) {
                case hold::back: set_position(m_position - m_line); break;
                case hold::forward: set_position(m_position + m_line); break;
                case hold::page_back: set_position(m_position - m_page); break;
                case hold::page_forward: set_position(m_position + m_page); break;
                default: break;
            }
            return m_position != before;
        }
        if (m_hold == hold::none) {
            return false;
        }
        if (!down) {
            if (m_hold == hold::thumb) {
                set_position(position_for_thumb(r, m_thumb_at));
            }
            m_hold = hold::none;
            return m_position != before;
        }
        if (m_hold == hold::thumb) {
            m_thumb_at = std::clamp(a - m_drag_offset, first_thumb, first_thumb + std::max(0, thumb_track(r)));
            return false;
        }
        // Held arrows and track parts repeat while the mouse stays over them
        const int thumb = thumb_offset(r);
        m_inside = r.contains(mouse) &&
                   (m_hold == hold::back           ? a < thickness
                    : m_hold == hold::forward      ? a >= len - thickness
                    : m_hold == hold::page_back    ? a >= thickness && a < thumb
                                                   : a >= thumb + thickness && a < len - thickness);
        if (m_inside && --m_repeat <= 0) {
            m_repeat = next_repeat;
            switch (m_hold) {
                case hold::back: set_position(m_position - m_line); break;
                case hold::forward: set_position(m_position + m_line); break;
                case hold::page_back: set_position(m_position - m_page); break;
                case hold::page_forward: set_position(m_position + m_page); break;
                default: break;
            }
        }
        return m_position != before;
    }

    void scrollbar::paint(const nkx::canvas& c, const look::theme& t, irect r) const {
        using look::obm;
        const bool vertical = m_orientation == orientation::vertical;
        const bool on = enabled();
        const bool back_down = m_hold == hold::back && m_inside;
        const bool forward_down = m_hold == hold::forward && m_inside;
        // The track: the scroll bar color inside a black outline
        look::fill(c, r.inset(1), t.color(res::sys_color::scrollbar));
        look::outline(c, r, t.color(res::sys_color::window_frame));
        if (vertical) {
            look::bitmap(c, t, !on ? obm::up_disabled : back_down ? obm::up_pressed : obm::up, r.x, r.y);
            look::bitmap(c, t, !on ? obm::down_disabled : forward_down ? obm::down_pressed : obm::down, r.x,
                         r.bottom() - thickness);
        } else {
            look::bitmap(c, t, !on ? obm::left_disabled : back_down ? obm::left_pressed : obm::left, r.x, r.y);
            look::bitmap(c, t, !on ? obm::right_disabled : forward_down ? obm::right_pressed : obm::right,
                         r.right() - thickness, r.y);
        }
        if (!on || length(r) < 3 * thickness) {
            return;
        }
        const int at = m_hold == hold::thumb ? m_thumb_at : thumb_offset(r);
        const irect thumb = vertical ? irect{r.x, r.y + at, thickness, thickness} : irect{r.x + at, r.y, thickness, thickness};
        raised_box(c, t, thumb);
    }
}
