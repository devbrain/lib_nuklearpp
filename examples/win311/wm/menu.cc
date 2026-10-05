/**
 * @file menu.cc
 * @brief Windows 3.1's menus
 */

#include "wm/menu.hh"

#include <algorithm>

namespace win311::wm {
    using res::sys_color;

    item_text split_item_text(std::string_view text) {
        const std::size_t tab = text.find('\t');
        if (tab == std::string_view::npos) {
            return {text, {}};
        }
        return {text.substr(0, tab), text.substr(tab + 1)};
    }

    popup_layout layout_popup(const std::vector<res::menu_item>& items, const menu_metrics& m, int x, int y) {
        int widest_label = 0;
        int widest_shortcut = 0;
        for (const res::menu_item& item : items) {
            if (item.separator) {
                continue;
            }
            const item_text t = split_item_text(item.text);
            widest_label = std::max(widest_label, m.text_width(t.label));
            if (!t.shortcut.empty()) {
                widest_shortcut = std::max(widest_shortcut, m.text_width(t.shortcut));
            }
        }
        const int shortcut_column = widest_shortcut > 0 ? m.average_char + widest_shortcut : 0;
        const int inner_w = m.check + 1 + widest_label + shortcut_column + m.check;

        popup_layout l;
        l.label_x = x + 1 + m.check + 1;
        l.shortcut_x = l.label_x + widest_label + m.average_char;
        int at = y + 1;
        for (const res::menu_item& item : items) {
            const int h = item.separator ? m.separator_height : m.item_height;
            l.items.push_back({x + 1, at, inner_w, h});
            at += h;
        }
        l.outer = {x, y, inner_w + 2, at + 1 - y};
        return l;
    }

    ipoint place_popup(ipoint size, ipoint below, int above_y, ipoint screen) {
        ipoint at = below;
        at.x = std::max(0, std::min(at.x, screen.x - size.x));
        if (at.y + size.y > screen.y) {
            at.y = std::max(0, above_y - size.y);
        }
        return at;
    }

    void paint_popup(const nkx::canvas& c, const look::theme& t, const std::vector<res::menu_item>& items,
                     const popup_layout& l, int highlighted) {
        const nkx::sdlpp::font& font = t.system_font();
        look::fill(c, l.outer.inset(1), t.color(sys_color::menu));
        look::outline(c, l.outer, t.color(sys_color::window_frame));
        for (std::size_t i = 0; i < items.size() && i < l.items.size(); ++i) {
            const res::menu_item& item = items[i];
            const irect r = l.items[i];
            if (item.separator) {
                look::fill(c, {r.x, r.y + 3, r.w, 1}, t.color(sys_color::window_frame));
                continue;
            }
            const bool lit = static_cast<int>(i) == highlighted;
            if (lit) {
                look::fill(c, r, t.color(sys_color::highlight));
            }
            const struct nk_color ink = lit           ? t.color(sys_color::highlight_text)
                                      : item.grayed   ? t.color(sys_color::gray_text)
                                                      : t.color(sys_color::menu_text);
            const item_text text = split_item_text(item.text);
            look::text(c, font, text.label, l.label_x, r.y, ink);
            if (!text.shortcut.empty()) {
                look::text(c, font, text.shortcut, l.shortcut_x, r.y, ink);
            }
            if (item.checked) {
                const int check = t.check_mask().height();
                look::check_mark(c, t, r.x + 1, r.y + (r.h - check) / 2, ink);
            }
            if (lit && item.grayed) {
                // Grayed text on the highlight: USER's GrayString, the text through a 50% pattern
                look::halftone(c, t, r, t.color(sys_color::highlight));
            }
        }
    }

    // ------------------------------------------------------------------------------------------------ tracking

    void menu_tracker::open(int index, bool held) {
        m_open = index;
        m_item = -1;
        m_held = held;
    }

    void menu_tracker::close() noexcept {
        m_open = -1;
        m_item = -1;
        m_held = false;
    }

    int menu_tracker::title_at(const std::vector<menu_title>& titles, struct nk_vec2 p) const {
        for (std::size_t i = 0; i < titles.size(); ++i) {
            if (titles[i].hot.contains(p)) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    int menu_tracker::item_at(struct nk_vec2 p) const {
        for (std::size_t i = 0; i < m_layout.items.size(); ++i) {
            if (m_layout.items[i].contains(p)) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    void menu_tracker::relayout(const std::vector<menu_title>& titles, const menu_metrics& m, ipoint screen) {
        const menu_title& title = titles[static_cast<std::size_t>(m_open)];
        const popup_layout size = layout_popup(title.items, m, 0, 0);
        const ipoint at = place_popup({size.outer.w, size.outer.h}, title.below, title.above_y, screen);
        m_layout = layout_popup(title.items, m, at.x, at.y);
    }

    menu_tracker::result menu_tracker::update(const std::vector<menu_title>& titles, const menu_metrics& m,
                                              ipoint screen, struct nk_vec2 mouse, bool pressed, bool down) {
        result r;
        if (m_open < 0 || m_open >= static_cast<int>(titles.size())) {
            close();
            return r;
        }
        relayout(titles, m, screen);
        const auto switch_to = [&](int title) {
            if (title >= 0 && title != m_open) {
                m_open = title;
                m_item = -1;
                relayout(titles, m, screen);
            }
        };

        const int title = title_at(titles, mouse);
        if (pressed && !m_held) {
            // A press while a menu is open: on its title it closes; another title opens; on the popup, the release
            // will choose; anywhere else it closes
            if (title == m_open) {
                close();
                return r;
            }
            if (title < 0 && !m_layout.outer.contains(mouse)) {
                close();
                return r;
            }
            m_held = true;
        }
        switch_to(title);

        const int item = item_at(mouse);
        const bool choosable = item >= 0 && !titles[static_cast<std::size_t>(m_open)].items[static_cast<std::size_t>(item)].separator;
        m_item = choosable ? item : -1;
        if (!m_held || down) {
            return r;
        }

        // The release
        m_held = false;
        if (m_item >= 0) {
            const res::menu_item& chosen = titles[static_cast<std::size_t>(m_open)].items[static_cast<std::size_t>(m_item)];
            if (!chosen.grayed) {
                r = {chosen.id, titles[static_cast<std::size_t>(m_open)].owner};
            }
            close();
            return r;
        }
        if (title == m_open || m_layout.outer.contains(mouse)) {
            return r; // stays open
        }
        close();
        return r;
    }
}
