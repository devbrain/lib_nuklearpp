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
        // The icons where they are; a title centered on the icon's column 15, 2 pixels under it, wrapped (when
        // IconTitleWrap) to the icon spacing less 8, as USER draws a minimized window's
        const res::system_settings& s = m_theme->settings();
        std::vector<struct nk_image> images;
        images.reserve(m_icons.size());
        std::vector<nkx::ui::icon_item> items;
        items.reserve(m_icons.size());
        int selected = -1;
        for (const icon& i : m_icons) {
            images.push_back(i.image != nullptr ? i.image->image() : nk_image_id(0));
            const ipoint at = m_at[i.id];
            if (i.id == m_selected) {
                selected = static_cast<int>(items.size());
            }
            items.push_back({.title = i.title, .icon = i.image != nullptr ? &images.back() : nullptr,
                             .selected_icon = nullptr, .overlay = nullptr,
                             .position = nk_vec2(static_cast<float>(at.x), static_cast<float>(at.y))});
        }
        m_view.lay_out(m_look, {}, &m_theme->icon_font().native(), items,
                       nk_rect(0, 0, look::screen_width, look::screen_height),
                       {.arrangement = nkx::ui::icon_arrangement::positioned,
                        .cell = nk_vec2(static_cast<float>(s.icon_spacing), static_cast<float>(s.icon_vertical_spacing)),
                        .icon_size = icon_size,
                        .icon_offset = nk_vec2(0, 0),
                        .title_gap = title_gap,
                        .title_center = title_center,
                        .title_width = static_cast<float>(s.icon_spacing - 8), // as Program Manager's item titles
                        .wrap = s.icon_title_wrap,
                        .movable = true,
                        .scrollable = false,
                        .text = m_theme->color(sys_color::window_text)},
                       {});
        m_view.selected = selected;

        // The mouse: a press on a window's part is that window's (it becomes the active one, not an icon)
        const auto in = nkx::input(ui);
        const struct nk_vec2 p = in.mouse_position();
        const bool press = in.pressed(nkx::mouse_button::left);
        const bool twice = in.pressed(nkx::mouse_button::double_click);
        if (nkx::ui::blocked_by_modal(ui, window_name)) {
            m_view.cancel(); // a modal came up during a drag: no move (the toolkit hides the mouse from the desktop)
        }
        const bool covered = (press || twice) && !m_view.captured() && nkx::ui::covered(ui, window_name, p);
        if (covered) {
            m_selected.clear();
            m_view.selected = -1; // painted unselected this frame
            return;
        }
        const nkx::ui::icon_view_events ev = m_view.update(p, press, twice, in.down(nkx::mouse_button::left));
        const auto id_of = [&](int i) { return m_icons[static_cast<std::size_t>(i)].id; };
        if (ev.pressed >= 0) {
            m_selected = id_of(ev.pressed);
        }
        if (ev.activated >= 0) {
            m_selected = id_of(ev.activated);
            m_events[id_of(ev.activated)].restore = true;
        }
        if (ev.clicked >= 0) {
            m_events[id_of(ev.clicked)].clicked = true;
        }
        if (ev.moved) {
            ipoint& at = m_at[id_of(ev.moved->first)];
            at = {at.x + static_cast<int>(ev.moved->second.x), at.y + static_cast<int>(ev.moved->second.y)};
        }
        if (ev.bare) {
            m_view.selected = selected; // a press on the bare desktop leaves the selection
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
        // The selected icon's title is highlighted whatever window is active
        m_view.paint(m_look, nkx::ui::default_scrollbar_painter(), {}, nkx::canvas(ctx), true, false);
    }
}
