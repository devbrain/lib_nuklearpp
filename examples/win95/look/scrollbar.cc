/**
 * @file scrollbar.cc
 * @brief Windows 95's scroll bar
 */

#include "look/scrollbar.hh"

#include <algorithm>

namespace win95::look {
    using res::sys_color;

    namespace {
        constexpr int first_repeat = 12; ///< frames before a held arrow repeats
        constexpr int next_repeat = 3;
        constexpr int min_thumb = 8;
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

    int scrollbar::along(irect r, struct nk_vec2 p) const noexcept {
        return m_orientation == orientation::vertical ? static_cast<int>(p.y) - r.y : static_cast<int>(p.x) - r.x;
    }

    bool scrollbar::has_thumb(irect r) const noexcept {
        return enabled() && length(r) - 2 * thickness >= min_thumb;
    }

    int scrollbar::thumb_length(irect r) const noexcept {
        const int track = length(r) - 2 * thickness;
        if (track < min_thumb) {
            return 0; // too short for a thumb: the arrows only
        }
        const long whole = static_cast<long>(m_maximum - m_minimum) + m_page;
        return std::clamp(static_cast<int>(static_cast<long>(track) * m_page / std::max(1L, whole)), min_thumb, track);
    }

    int scrollbar::thumb_offset(irect r) const noexcept {
        const int room = length(r) - 2 * thickness - thumb_length(r);
        if (m_maximum == m_minimum || room <= 0) {
            return thickness;
        }
        return thickness + static_cast<int>(static_cast<long>(m_position - m_minimum) * room / (m_maximum - m_minimum));
    }

    int scrollbar::position_for_thumb(irect r, int offset) const noexcept {
        const int room = length(r) - 2 * thickness - thumb_length(r);
        if (room <= 0) {
            return m_minimum;
        }
        const int at = std::clamp(offset - thickness, 0, room);
        return m_minimum + static_cast<int>((static_cast<long>(at) * (m_maximum - m_minimum) + room / 2) / room);
    }

    void scrollbar::step(hold h) noexcept {
        switch (h) {
            case hold::back: set_position(m_position - m_line); break;
            case hold::forward: set_position(m_position + m_line); break;
            case hold::page_back: set_position(m_position - m_page); break;
            case hold::page_forward: set_position(m_position + m_page); break;
            default: break;
        }
    }

    bool scrollbar::update(irect r, struct nk_vec2 mouse, bool pressed, bool down) {
        const int before = m_position;
        const int a = along(r, mouse);
        const int len = length(r);
        if (pressed && r.contains(mouse) && enabled()) {
            const int thumb = thumb_offset(r);
            const int arrow_len = std::min(thickness, len / 2);
            m_hold = a < arrow_len                      ? hold::back
                   : a >= len - arrow_len              ? hold::forward
                   : !has_thumb(r)                     ? hold::none
                   : a < thumb                         ? hold::page_back
                   : a >= thumb + thumb_length(r)      ? hold::page_forward
                                                       : hold::thumb;
            if (m_hold == hold::none) {
                return false;
            }
            m_inside = true;
            m_repeat = first_repeat;
            m_drag_offset = a - thumb;
            step(m_hold);
            return m_position != before;
        }
        if (m_hold == hold::none) {
            return false;
        }
        if (!down) {
            m_hold = hold::none;
            return false;
        }
        if (m_hold == hold::thumb) {
            set_position(position_for_thumb(r, a - m_drag_offset));
            return m_position != before;
        }
        const int thumb = thumb_offset(r);
        m_inside = r.contains(mouse) &&
                   (m_hold == hold::back        ? a < thickness
                    : m_hold == hold::forward   ? a >= len - thickness
                    : m_hold == hold::page_back ? a >= thickness && a < thumb
                                                : a >= thumb + thumb_length(r) && a < len - thickness);
        if (m_inside && --m_repeat <= 0) {
            m_repeat = next_repeat;
            step(m_hold);
        }
        return m_position != before;
    }

    void scrollbar::paint(const nkx::canvas& c, const theme& t, irect r) const {
        const bool vertical = m_orientation == orientation::vertical;
        const bool on = enabled();
        // The track: the face dithered with white
        fill(c, r, t.color(sys_color::button_face));
        c.image(r.nk(), t.halftone().sub_image(r.nk()), t.color(sys_color::button_highlight));
        // The arrows: square, or halves of a bar shorter than two of them
        const int arrow_len = std::min(thickness, length(r) / 2);
        const irect back = vertical ? irect{r.x, r.y, r.w, arrow_len} : irect{r.x, r.y, arrow_len, r.h};
        const irect forward = vertical ? irect{r.x, r.bottom() - arrow_len, r.w, arrow_len}
                                       : irect{r.right() - arrow_len, r.y, arrow_len, r.h};
        const bool back_down = m_hold == hold::back && m_inside;
        const bool forward_down = m_hold == hold::forward && m_inside;
        const auto arrow = [&](irect b, char g, bool down) {
            fill(c, b, t.color(sys_color::button_face));
            if (down) {
                frame(c, b, t.color(sys_color::button_shadow), t.color(sys_color::button_shadow));
            } else {
                draw_edge(c, t, b, edge::button);
            }
            const int d = down ? 1 : 0;
            const irect inner{b.x + 2 + d, b.y + 2 + d, b.w - 4, b.h - 4};
            const int size = std::min(inner.w, inner.h);
            if (on) {
                glyph(c, t, size, g, inner, t.color(sys_color::button_text));
            } else {
                embossed_glyph(c, t, size, g, inner);
            }
        };
        arrow(back, vertical ? '5' : '3', back_down);
        arrow(forward, vertical ? '6' : '4', forward_down);
        if (!has_thumb(r)) {
            return;
        }
        const int at = thumb_offset(r);
        const int tl = thumb_length(r);
        const irect thumb = vertical ? irect{r.x, r.y + at, r.w, tl} : irect{r.x + at, r.y, tl, r.h};
        fill(c, thumb, t.color(sys_color::button_face));
        draw_edge(c, t, thumb, edge::button);
    }
}
