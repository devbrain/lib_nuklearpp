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
            w.m_view.selected = 0;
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
        const int view_w = static_cast<int>(m_view.view().w);
        const int columns = std::max(1, (view_w > 0 ? view_w : m_place.normal.w) / spacing);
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
        m_view.selected = static_cast<int>(m_items.size()) - 1;
    }

    void group_window::remove_item(int index) {
        if (index < 0 || index >= static_cast<int>(m_items.size())) {
            return;
        }
        m_items.erase(m_items.begin() + index);
        m_view.selected = m_items.empty() ? -1 : std::min(index, static_cast<int>(m_items.size()) - 1);
    }

    void group_window::layout(const look::theme& t, const nkx::ui::widget_painter& painter, irect client) {
        // Each icon 2 pixels in from its item's position, its title 1 under it centered on its middle column,
        // wrapped to the icon spacing less 8; the scroll bars overlap the client area's frame lines by a pixel
        std::vector<struct nk_image> images;
        images.reserve(m_items.size());
        std::vector<nkx::ui::icon_item> items;
        items.reserve(m_items.size());
        for (const item& it : m_items) {
            images.push_back(it.icon.image());
            items.push_back({.title = it.title, .icon = &images.back(), .selected_icon = nullptr, .overlay = nullptr,
                             .position = nk_vec2(static_cast<float>(it.position.x), static_cast<float>(it.position.y))});
        }
        const res::system_settings& s = t.settings();
        m_view.lay_out(painter, {}, &t.icon_font().native(), items, client.nk(),
                       {.arrangement = nkx::ui::icon_arrangement::positioned,
                        .cell = nk_vec2(static_cast<float>(s.icon_spacing), static_cast<float>(s.icon_vertical_spacing)),
                        .icon_size = icon_size,
                        .icon_offset = nk_vec2(icon_inset, icon_inset),
                        .title_gap = title_gap,
                        .title_center = icon_size / 2,
                        .title_width = static_cast<float>(title_width(t)),
                        .wrap = s.icon_title_wrap,
                        .movable = false,
                        .bar_overlap = 1,
                        .live_thumb = false,
                        .text = t.color(res::sys_color::window_text)},
                       wm::scroll_metrics);
    }

    bool group_window::on_scrollbar(struct nk_vec2 p) const {
        return m_view.on_scrollbar(p);
    }

    void group_window::cancel_scroll() noexcept {
        m_view.cancel();
    }

    bool group_window::scroll(struct nk_vec2 mouse, bool pressed, bool down) {
        (void)m_view.update(mouse, pressed, false, down);
        return m_view.captured();
    }

    bool group_window::wheel(float notches, bool horizontal) {
        constexpr int lines_per_notch = 3; // Windows' default since wheels came (Windows 3.1 had none)
        const int lines = -static_cast<int>(notches * lines_per_notch);
        if (lines == 0) {
            return false;
        }
        nkx::ui::scrollbar_state& v = m_view.vertical();
        nkx::ui::scrollbar_state& h = m_view.horizontal();
        nkx::ui::scrollbar_state& bar = !horizontal && v.enabled() ? v : h;
        if (!bar.enabled()) {
            return false;
        }
        const int before = bar.position();
        bar.scroll_lines(lines);
        return bar.position() != before;
    }

    void group_window::paint_client(const nkx::canvas& c, const look::theme& t, const nkx::ui::widget_painter& painter,
                                    const nkx::ui::scrollbar_painter& bars, bool active) const {
        look::fill(c, irect{static_cast<int>(m_view.view().x), static_cast<int>(m_view.view().y),
                            static_cast<int>(m_view.view().w), static_cast<int>(m_view.view().h)},
                   t.color(res::sys_color::window));
        m_view.paint(painter, bars, {}, c, active, false);
    }
}
