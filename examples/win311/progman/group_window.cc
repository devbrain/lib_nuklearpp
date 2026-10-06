/**
 * @file group_window.cc
 * @brief Program Manager's group windows
 */

#include "progman/group_window.hh"

#include "look/theme.hh"

#include <algorithm>
#include <cstdlib>

namespace win311::progman {
    namespace {
        constexpr int icon_size = 32;
        constexpr int icon_inset = 2;   ///< from the item's position to its icon
        constexpr int title_gap = 1;    ///< from the icon's bottom to its title (Program Manager draws item titles)
    }

    int title_width(const look::theme& t) {
        return t.settings().icon_spacing - 8;
    }

    nkx::expected<group_window, std::string> group_window::from(const res::group& g, ::sdlpp::renderer& renderer) {
        group_window w;
        w.m_name = g.name;
        w.m_place.normal = {g.normal.left, g.normal.top, g.normal.right - g.normal.left, g.normal.bottom - g.normal.top};
        w.m_place.state = g.show == 2 || g.show == 6 || g.show == 7 ? wm::show::minimized
                        : g.show == 3                              ? wm::show::maximized
                                                                   : wm::show::normal;
        if (g.minimized_at.x != -1 || g.minimized_at.y != -1) {
            w.m_place.icon_at = wm::ipoint{g.minimized_at.x, g.minimized_at.y};
        }
        for (const auto& slot : g.slots) {
            if (!slot) {
                continue;
            }
            auto icon = look::to_texture(renderer, slot->icon);
            if (!icon) {
                return nkx::make_unexpected(g.name + ": " + slot->name + ": " + icon.error());
            }
            item it{.title = slot->name, .command = slot->command, .icon = std::move(*icon),
                    .position = {slot->position.x, slot->position.y},
                    .working_directory = slot->working_directory, .shortcut = "None",
                    .run_minimized = slot->run_minimized, .icon_path = slot->icon_path,
                    .icon_index = slot->icon_index};
            if (slot->hotkey != 0) {
                // The hotkey word: the key's code, then HOTKEYF_SHIFT 1, CONTROL 2, ALT 4 in the high byte
                const int mods = slot->hotkey >> 8;
                it.shortcut = std::string((mods & 2) != 0 ? "Ctrl + " : "") + ((mods & 4) != 0 ? "Alt + " : "") +
                              ((mods & 1) != 0 ? "Shift + " : "") + static_cast<char>(slot->hotkey & 0xFF);
            }
            w.m_items.push_back(std::move(it));
        }
        if (!w.m_items.empty()) {
            w.m_selected = 0;
        }
        return w;
    }

    group_window group_window::empty(std::string name, wm::placement place) {
        group_window w;
        w.m_name = std::move(name);
        w.m_place = place;
        return w;
    }

    void group_window::add_item(const look::theme& t, item it) {
        const int spacing = t.settings().icon_spacing;
        const int vspacing = t.settings().icon_vertical_spacing;
        const int columns = std::max(1, (m_view.w > 0 ? m_view.w : m_place.normal.w) / spacing);
        for (int n = 0;; ++n) {
            const wm::ipoint at{(n % columns) * spacing + (spacing - icon_size) / 2, (n / columns) * vspacing};
            const bool taken = std::ranges::any_of(m_items, [&](const item& other) {
                return std::abs(other.position.x - at.x) < spacing / 2 && std::abs(other.position.y - at.y) < vspacing / 2;
            });
            if (!taken) {
                it.position = at;
                break;
            }
        }
        m_items.push_back(std::move(it));
        m_selected = static_cast<int>(m_items.size()) - 1;
    }

    void group_window::remove_item(int index) {
        if (index < 0 || index >= static_cast<int>(m_items.size())) {
            return;
        }
        m_items.erase(m_items.begin() + index);
        m_selected = m_items.empty() ? -1 : std::min(index, static_cast<int>(m_items.size()) - 1);
    }

    irect group_window::icon_rect(const item& it) const {
        return {m_view.x + it.position.x - m_horizontal.position() + icon_inset,
                m_view.y + it.position.y - m_vertical.position() + icon_inset, icon_size, icon_size};
    }

    irect group_window::item_extent(const look::theme& t, const item& it) const {
        const nkx::sdlpp::font& font = t.icon_font();
        const auto lines = look::wrap_title(font, it.title, title_width(t));
        int widest = 0;
        for (const auto& l : lines) {
            widest = std::max(widest, look::text_width(font, l));
        }
        const int center = it.position.x + icon_inset + icon_size / 2;
        const int left = std::min(it.position.x + icon_inset, center - (widest + 4) / 2);
        const int right = std::max(it.position.x + icon_inset + icon_size, center - (widest + 4) / 2 + widest + 4);
        const int bottom = it.position.y + icon_inset + icon_size + title_gap +
                           static_cast<int>(lines.size()) * static_cast<int>(font.height()) + 2;
        return {left, it.position.y + icon_inset, right - left, bottom - (it.position.y + icon_inset)};
    }

    void group_window::layout(const look::theme& t, irect client) {
        // The items' extent, and the client area's own (0, 0, w, h)
        int left = 0, top = 0, right = 0, bottom = 0;
        for (const item& it : m_items) {
            const irect e = item_extent(t, it);
            left = std::min(left, e.x);
            top = std::min(top, e.y);
            right = std::max(right, e.right());
            bottom = std::max(bottom, e.bottom());
        }
        // A bar narrows the view by its thickness less the line it shares with the frame; one bar can make the
        // other necessary
        const int bar = wm::scrollbar_look::thickness - 1;
        bool need_v = false, need_h = false;
        for (int pass = 0; pass < 2; ++pass) {
            const int w = client.w - (need_v ? bar : 0);
            const int h = client.h - (need_h ? bar : 0);
            need_h = left < 0 || right > w;
            need_v = top < 0 || bottom > h;
        }
        m_view = {client.x, client.y, client.w - (need_v ? bar : 0), client.h - (need_h ? bar : 0)};
        // The bars overlap the frame's lines (and each other's) by a pixel
        m_vbar = need_v ? irect{m_view.right(), client.y - 1, wm::scrollbar_look::thickness, m_view.h + 2} : irect{};
        m_hbar = need_h ? irect{client.x - 1, m_view.bottom(), m_view.w + 2, wm::scrollbar_look::thickness} : irect{};
        m_corner = need_v && need_h ? irect{m_view.right() + 1, m_view.bottom() + 1, bar - 1, bar - 1} : irect{};
        m_vertical.set_range(need_v ? top : 0, need_v ? std::max(top, bottom - m_view.h) : 0, m_view.h,
                             t.settings().icon_vertical_spacing / 4);
        m_horizontal.set_range(need_h ? left : 0, need_h ? std::max(left, right - m_view.w) : 0, m_view.w,
                               t.settings().icon_spacing / 4);
    }

    bool group_window::on_scrollbar(struct nk_vec2 p) const {
        return (!m_vbar.empty() && m_vbar.contains(p)) || (!m_hbar.empty() && m_hbar.contains(p));
    }

    bool group_window::scroll(struct nk_vec2 mouse, bool pressed, bool down) {
        if (!m_vbar.empty()) {
            m_vertical.update(m_vbar.nk(), wm::scroll_metrics, mouse, pressed, down, wm::scroll_options);
        }
        if (!m_hbar.empty()) {
            m_horizontal.update(m_hbar.nk(), wm::scroll_metrics, mouse, pressed, down, wm::scroll_options);
        }
        return m_vertical.captured() || m_horizontal.captured();
    }

    bool group_window::wheel(float notches, bool horizontal) {
        constexpr int lines_per_notch = 3; // Windows' default since wheels came (Windows 3.1 had none)
        const int lines = -static_cast<int>(notches * lines_per_notch);
        if (lines == 0) {
            return false;
        }
        const bool use_v = !horizontal && m_vertical.enabled() && !m_vbar.empty();
        nkx::ui::scrollbar_state& bar = use_v ? m_vertical : m_horizontal;
        if (!bar.enabled() || (use_v ? m_vbar : m_hbar).empty()) {
            return false;
        }
        const int before = bar.position();
        bar.scroll_lines(lines);
        return bar.position() != before;
    }

    int group_window::item_at(const look::theme& t, struct nk_vec2 p) const {
        if (!m_view.contains(p)) {
            return -1;
        }
        const nkx::sdlpp::font& font = t.icon_font();
        for (int i = static_cast<int>(m_items.size()) - 1; i >= 0; --i) {
            const item& it = m_items[static_cast<std::size_t>(i)];
            const irect icon = icon_rect(it);
            if (icon.contains(p)) {
                return i;
            }
            const auto lines = look::wrap_title(font, it.title, title_width(t));
            int widest = 0;
            for (const auto& l : lines) {
                widest = std::max(widest, look::text_width(font, l));
            }
            const irect title{icon.x + icon_size / 2 - (widest + 4) / 2, icon.bottom() + title_gap, widest + 4,
                              static_cast<int>(lines.size()) * static_cast<int>(font.height()) + 2};
            if (title.contains(p)) {
                return i;
            }
        }
        return -1;
    }

    void group_window::paint_client(const nkx::canvas& c, const look::theme& t, bool active) const {
        look::fill(c, m_view, t.color(res::sys_color::window));
        {
            const auto clip = c.clip(m_view.nk());
            for (std::size_t i = 0; i < m_items.size(); ++i) {
                const item& it = m_items[i];
                const irect icon = icon_rect(it);
                c.image(icon.nk(), it.icon.image());
                look::icon_title(c, t, it.title, icon.x + icon_size / 2, icon.bottom() + title_gap, title_width(t),
                                 t.settings().icon_title_wrap, active && static_cast<int>(i) == m_selected,
                                 t.color(res::sys_color::window_text));
            }
        }
        if (!m_vbar.empty()) {
            wm::paint_scrollbar(c, t, m_vertical, m_vbar);
        }
        if (!m_hbar.empty()) {
            wm::paint_scrollbar(c, t, m_horizontal, m_hbar);
        }
        if (!m_corner.empty()) {
            look::fill(c, m_corner, t.color(res::sys_color::btn_face));
        }
    }
}
