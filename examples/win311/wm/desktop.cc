/**
 * @file desktop.cc
 * @brief The desktop's icons
 */

#include "wm/desktop.hh"

#include "look/paint.hh"

#include <nuklearpp/input.hh>

#include <algorithm>

namespace win311::wm {
    using res::sys_color;

    namespace {
        constexpr int icon_size = 32;
        // USER draws a minimized window's title 2 pixels under the icon, centered on its middle column (15 of 32)
        constexpr int title_gap = 2;
        constexpr int title_center = 15;
    }

    look::irect desktop::slot(int n) const {
        const res::system_settings& s = m_theme->settings();
        const int per_row = std::max(1, look::screen_width / s.icon_spacing);
        const int col = n % per_row;
        const int row = n / per_row;
        return {col * s.icon_spacing + (s.icon_spacing - icon_size) / 2,
                look::screen_height - (row + 1) * s.icon_vertical_spacing, icon_size, icon_size};
    }

    bool desktop::taken(const ipoint& at, std::string_view except) const {
        // This frame's icons and last frame's (those not added yet this frame keep their places)
        const auto at_place = [&](const std::string& id) {
            if (id == except) {
                return false;
            }
            const auto it = m_at.find(id);
            return it != m_at.end() && it->second.x == at.x && it->second.y == at.y;
        };
        return std::ranges::any_of(m_icons, [&](const icon& i) { return at_place(i.id); }) ||
               std::ranges::any_of(m_prev, at_place);
    }

    void desktop::begin_frame() {
        m_prev.clear();
        for (const icon& i : m_icons) {
            m_prev.push_back(i.id);
        }
        m_icons.clear();
        m_events.clear();
    }

    void desktop::add(icon i) {
        if (!m_at.contains(i.id) || taken(m_at[i.id], i.id)) {
            // A new icon: the first free slot, and it is selected (the window just minimized)
            for (int n = 0;; ++n) {
                const look::irect r = slot(n);
                if (!taken({r.x, r.y}, i.id)) {
                    m_at[i.id] = {r.x, r.y};
                    break;
                }
            }
            m_selected = i.id;
        }
        m_icons.push_back(std::move(i));
    }

    look::irect desktop::rect_of(std::string_view id) const {
        const bool added = std::ranges::any_of(m_icons, [&](const icon& i) { return i.id == id; });
        const auto it = m_at.find(id);
        if (!added || it == m_at.end()) {
            return {};
        }
        return {it->second.x, it->second.y, icon_size, icon_size};
    }

    desktop::events desktop::events_of(std::string_view id) const {
        const auto it = m_events.find(id);
        return it != m_events.end() ? it->second : events{};
    }

    void desktop::update(nkx::ui::context& ui) {
        const auto in = nkx::input(ui);
        const struct nk_vec2 p = in.mouse_position();
        if (!m_pressed.empty()) {
            // A press on an icon: dragged, the icon follows; released unmoved, a click
            auto it = m_at.find(m_pressed);
            if (it == m_at.end() || rect_of(m_pressed).empty()) {
                m_pressed.clear();
                return;
            }
            const int dx = static_cast<int>(p.x - m_press.x), dy = static_cast<int>(p.y - m_press.y);
            m_moved = m_moved || dx != 0 || dy != 0;
            if (m_moved) {
                it->second = {m_press_at.x + dx, m_press_at.y + dy};
            }
            if (!in.down(nkx::mouse_button::left)) {
                if (!m_moved) {
                    m_events[m_pressed].clicked = true;
                }
                m_pressed.clear();
            }
            return;
        }
        const bool press = in.pressed(nkx::mouse_button::left);
        const bool twice = in.pressed(nkx::mouse_button::double_click);
        if (!press && !twice) {
            return;
        }
        if (nkx::ui::covered(ui, window_name, p)) {
            m_selected.clear(); // a window's: it becomes the active one, not an icon
            return;
        }
        // The topmost icon under the mouse: the last added
        for (auto it = m_icons.rbegin(); it != m_icons.rend(); ++it) {
            if (!rect_of(it->id).contains(p)) {
                continue;
            }
            m_selected = it->id;
            if (twice) {
                m_events[it->id].restore = true;
            } else {
                m_pressed = it->id;
                m_press = p;
                m_press_at = m_at[it->id];
                m_moved = false;
            }
            return;
        }
    }

    void desktop::arrange() {
        int n = 0;
        for (const icon& i : m_icons) {
            const look::irect r = slot(n++);
            m_at[i.id] = {r.x, r.y};
        }
    }

    void desktop::paint(nkx::context_ref ctx) const {
        const look::theme& t = *m_theme;
        const nkx::canvas c(ctx);
        const int title_width = t.settings().icon_spacing - 8; // as Program Manager's item titles
        for (const icon& i : m_icons) {
            const look::irect r = rect_of(i.id);
            if (i.image != nullptr) {
                c.image(r.nk(), i.image->image());
            }
            look::icon_title(c, t, i.title, r.x + title_center, r.bottom() + title_gap, title_width,
                             t.settings().icon_title_wrap, i.id == m_selected, t.color(sys_color::window_text));
        }
    }
}
