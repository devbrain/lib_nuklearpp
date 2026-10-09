/**
 * @file scrollbar.cc
 * @brief Windows 95's scroll bar look
 */

#include "look/scrollbar.hh"

#include <algorithm>

namespace win95::look {
    using res::sys_color;

    nkx::ui::scrollbar_metrics scrollbar_look::metrics(const nkx::ui::resolved_theme&) const {
        return scroll_metrics;
    }

    void scrollbar_look::paint(const nkx::canvas& c, const nkx::ui::scrollbar_view& v,
                               const nkx::ui::resolved_theme&) const {
        const theme& t = *m_theme;
        const bool vertical = v.axis == nkx::ui::scroll_axis::vertical;
        const irect r = v.bounds.to<irect>();
        // The track: the face dithered with white
        fill(c, r, t.color(sys_color::button_face));
        c.image(r, t.halftone().sub_image(r), t.color(sys_color::button_highlight));
        // The arrows: raised, pressed flat with the glyph a pixel down and right; grayed with nothing to scroll
        const auto arrow = [&](struct nk_rect area, char g, bool down) {
            const irect b = nkx::rect(area).to<irect>();
            fill(c, b, t.color(sys_color::button_face));
            if (down) {
                frame(c, b, t.color(sys_color::button_shadow), t.color(sys_color::button_shadow));
            } else {
                draw_edge(c, t, b, edge::button);
            }
            const int d = down ? 1 : 0;
            const irect inner{b.x + 2 + d, b.y + 2 + d, b.w - 4, b.h - 4};
            const int size = std::min(inner.w, inner.h);
            if (v.enabled) {
                glyph(c, t, size, g, inner, t.color(sys_color::button_text));
            } else {
                embossed_glyph(c, t, size, g, inner);
            }
        };
        arrow(v.back, vertical ? '5' : '3', v.pressed == nkx::ui::scroll_part::back);
        arrow(v.forward, vertical ? '6' : '4', v.pressed == nkx::ui::scroll_part::forward);
        if (v.thumb.w > 0 && v.thumb.h > 0) {
            const irect thumb = v.thumb.to<irect>();
            fill(c, thumb, t.color(sys_color::button_face));
            draw_edge(c, t, thumb, edge::button);
        }
    }
}
