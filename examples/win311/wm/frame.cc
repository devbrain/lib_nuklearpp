/**
 * @file frame.cc
 * @brief Framed windows: layout, hit testing, painting
 */

#include "wm/frame.hh"

namespace win311::wm {
    using res::sys_color;

    frame_layout layout_frame(irect outer, const frame_style& style, const metrics& m) {
        frame_layout l;
        l.outer = outer;
        const irect inner = outer.inset(m.frame);
        l.caption = {inner.x, inner.y, inner.w, m.bar};
        l.sysmenu = {inner.x, inner.y, m.box, m.bar};
        int right = inner.right();
        if (style.maximize_box) {
            l.maximize = {right - m.button, inner.y, m.button, m.bar};
            right = l.maximize.x;
        }
        if (style.minimize_box) {
            l.minimize = {right - m.button, inner.y, m.button, m.bar};
            right = l.minimize.x;
        }
        const int title_left = l.sysmenu.right() + 1; // after the line
        l.title = {title_left, inner.y, right - title_left, m.bar};
        int top = l.caption.bottom() + 1;              // after the caption's line
        if (style.menu_bar) {
            l.menu_bar = {inner.x, top, inner.w, m.bar};
            top = l.menu_bar.bottom() + 1;
        }
        l.client = {inner.x, top, inner.w, inner.bottom() - top};
        return l;
    }

    irect outer_for_client(irect client, const frame_style& style, const metrics& m) {
        const int above = m.frame + m.bar + 1 + (style.menu_bar ? m.bar + 1 : 0);
        return {client.x - m.frame, client.y - above, client.w + 2 * m.frame, client.h + above + m.frame};
    }

    part hit_test(const frame_layout& l, const frame_style& style, const metrics& m, struct nk_vec2 p) {
        if (!l.outer.contains(p)) {
            return part::none;
        }
        const irect inner = l.outer.inset(m.frame);
        if (!inner.contains(p)) {
            if (!style.sizable) {
                return part::frame;
            }
            const int x = static_cast<int>(p.x) - l.outer.x;
            const int y = static_cast<int>(p.y) - l.outer.y;
            const int c = m.corner();
            const bool left = x < c, right = x >= l.outer.w - c, top = y < c, bottom = y >= l.outer.h - c;
            const bool on_left = x < m.frame, on_right = x >= l.outer.w - m.frame;
            const bool on_top = y < m.frame, on_bottom = y >= l.outer.h - m.frame;
            if ((on_top || on_left) && top && left) return part::top_left;
            if ((on_top || on_right) && top && right) return part::top_right;
            if ((on_bottom || on_left) && bottom && left) return part::bottom_left;
            if ((on_bottom || on_right) && bottom && right) return part::bottom_right;
            if (on_top) return part::top;
            if (on_bottom) return part::bottom;
            return on_left ? part::left : part::right;
        }
        if (l.sysmenu.contains(p)) return part::sysmenu;
        if (!l.minimize.empty() && l.minimize.contains(p)) return part::minimize;
        if (!l.maximize.empty() && l.maximize.contains(p)) return part::maximize;
        if (static_cast<int>(p.y) <= l.caption.bottom()) return part::caption; // the line counts
        if (!l.menu_bar.empty() && static_cast<int>(p.y) <= l.menu_bar.bottom()) return part::menu_bar;
        return part::client;
    }

    void paint_frame(const nkx::canvas& c, const look::theme& t, const frame_layout& l, const frame_style& style,
                     const metrics& m, const frame_paint& p) {
        const struct nk_color line = t.color(sys_color::window_frame);
        const struct nk_color border = t.color(p.active ? sys_color::active_border : sys_color::inactive_border);
        if (style.sizable) {
            look::sizing_frame(c, l.outer, m.frame, m.corner(), border, line);
        } else {
            look::outline(c, l.outer, line);
        }

        // Caption: the bar, its line, the system menu box and its line, the buttons, the title
        look::fill(c, l.caption, t.color(p.active ? sys_color::active_caption : sys_color::inactive_caption));
        look::fill(c, {l.caption.x, l.caption.bottom(), l.caption.w, 1}, line);
        look::bitmap_part(c, t, look::obm::sysmenu, {style.mdi_child ? m.box : 0, 0, m.box, m.bar}, l.sysmenu.x,
                          l.sysmenu.y, p.pressed == part::sysmenu); // an open system menu inverts its box
        look::fill(c, {l.sysmenu.right(), l.sysmenu.y, 1, m.bar}, line);
        if (!l.minimize.empty()) {
            look::bitmap(c, t, p.pressed == part::minimize ? look::obm::reduce_pressed : look::obm::reduce, l.minimize.x,
                         l.minimize.y);
        }
        if (!l.maximize.empty()) {
            const bool down = p.pressed == part::maximize;
            const look::obm which = p.maximized ? (down ? look::obm::restore_pressed : look::obm::restore)
                                                : (down ? look::obm::zoom_pressed : look::obm::zoom);
            look::bitmap(c, t, which, l.maximize.x, l.maximize.y);
        }
        {
            const nkx::sdlpp::font& font = t.system_font();
            const int w = look::text_width(font, p.title);
            const int h = static_cast<int>(font.height());
            const auto clip = c.clip(l.title.nk());
            look::text(c, font, p.title, l.title.x + (l.title.w - w) / 2, l.title.y + (m.bar - h) / 2,
                       t.color(p.active ? sys_color::caption_text : sys_color::inactive_caption_text));
        }

        if (!l.menu_bar.empty()) {
            look::fill(c, l.menu_bar, t.color(sys_color::menu));
            look::fill(c, {l.menu_bar.x, l.menu_bar.bottom(), l.menu_bar.w, 1}, line);
        }
    }

    dialog_layout layout_dialog(irect client) {
        dialog_layout l;
        l.client = client;
        l.outer = {client.x - 5, client.y - 24, client.w + 10, client.h + 29};
        l.caption = {client.x + 1, client.y - 19, client.w - 2, 18};
        l.sysmenu = {client.x + 1, client.y - 19, 18, 18};
        l.title = {client.x + 20, client.y - 19, client.w - 21, 18};
        return l;
    }

    void paint_dialog_frame(const nkx::canvas& c, const look::theme& t, const dialog_layout& l, std::string_view title,
                            bool active, bool sysmenu_open) {
        using res::sys_color;
        const struct nk_color frame = t.color(sys_color::window_frame);
        const struct nk_color band = t.color(active ? sys_color::active_caption : sys_color::inactive_caption);
        look::outline(c, l.outer, frame);
        look::fill(c, l.outer.inset(1), band);
        // The white round the caption, and the client area
        look::fill(c, {l.client.x, l.client.y - 20, l.client.w, l.client.h + 20}, t.color(sys_color::window));
        look::fill(c, l.caption, band);
        look::bitmap_part(c, t, look::obm::sysmenu, {0, 0, 18, 18}, l.sysmenu.x, l.sysmenu.y, sysmenu_open);
        look::fill(c, {l.sysmenu.right(), l.caption.y, 1, l.caption.h}, frame);
        look::fill(c, {l.caption.x, l.caption.bottom(), l.caption.w, 1}, frame);
        const nkx::sdlpp::font& font = t.system_font();
        const int w = look::text_width(font, title);
        const int h = static_cast<int>(font.height());
        const auto clip = c.clip(l.title.nk());
        look::text(c, font, title, l.title.x + (l.title.w - w) / 2, l.title.y + (l.title.h - h) / 2,
                   t.color(active ? sys_color::caption_text : sys_color::inactive_caption_text));
    }
}
