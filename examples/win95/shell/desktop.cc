/**
 * @file desktop.cc
 * @brief The desktop
 */

#include "shell/desktop.hh"

#include <nuklearpp/input.hh>

#include <array>

namespace win95::shell {
    using look::irect;
    using res::sys_color;

    namespace {
        constexpr int icon_size = 32;

        /// The text color for titles on the desktop's color: white on a dark one, black on a light one
        [[nodiscard]] struct nk_color title_ink(struct nk_color background) {
            const int luma = background.r * 30 + background.g * 59 + background.b * 11;
            return luma < 128 * 100 ? nk_rgb(255, 255, 255) : nk_rgb(0, 0, 0);
        }
    }

    desktop::desktop(const look::theme& t, std::vector<res::desktop_object> objects, irect work_area)
        : m_theme(&t),
          m_objects(std::move(objects)),
          m_area(work_area) {
    }

    std::optional<std::size_t> desktop::selected() const noexcept {
        return m_view.selected >= 0 ? std::optional(static_cast<std::size_t>(m_view.selected)) : std::nullopt;
    }

    std::optional<std::size_t> desktop::update(nkx::ui::context& ui) {
        // The icons: columns from the top left, each title centered under its icon, 4 pixels down, wrapped to the
        // cell less 2 a side, in the color that shows on the desktop's
        const look::theme& t = *m_theme;
        const res::appearance& a = t.appearance();
        std::vector<std::array<struct nk_image, 3>> images; // the icons, selected and plain, and the arrow
        images.reserve(m_objects.size());
        std::vector<nkx::ui::icon_item> items;
        items.reserve(m_objects.size());
        for (const res::desktop_object& o : m_objects) {
            images.push_back({t.icon(o.icon, icon_size).image(), t.selected_icon(o.icon, icon_size).image(),
                              t.shortcut_arrow(icon_size).image()});
            items.push_back({.title = o.name,
                             .icon = &images.back()[0],
                             .selected_icon = &images.back()[1],
                             .overlay = o.shortcut ? &images.back()[2] : nullptr,
                             .position = {}});
        }
        m_view.lay_out(ui, items, m_area.nk(),
                       {.arrangement = nkx::ui::icon_arrangement::columns,
                        .cell = nk_vec2(static_cast<float>(a.icon_spacing), static_cast<float>(a.icon_vertical_spacing)),
                        .icon_size = icon_size,
                        .title_gap = 4,
                        .scrollable = false,
                        .text = title_ink(t.color(sys_color::background))});
        // The mouse, where no window covers the desktop
        const auto in = nkx::input(ui);
        const struct nk_vec2 p = in.mouse_position();
        const bool mine = !nkx::ui::covered(ui, window_name, p) && m_area.contains(p);
        const bool press = mine && (in.pressed(nkx::mouse_button::left) || in.pressed(nkx::mouse_button::right));
        if (nkx::ui::blocked_by_modal(ui, window_name)) {
            m_view.cancel(); // a modal came up during a press: it is cancelled (toolkit.md §17.6)
        }
        const nkx::ui::icon_view_events ev =
            m_view.update(p, press, mine && in.pressed(nkx::mouse_button::double_click), in.down(nkx::mouse_button::left));
        return ev.activated >= 0 ? std::optional(static_cast<std::size_t>(ev.activated)) : std::nullopt;
    }

    void desktop::paint(const nkx::ui::context& ui) const {
        const look::theme& t = *m_theme;
        const nkx::canvas c(ui.ref());
        look::fill(c, {0, 0, t.screen_width(), t.screen_height()}, t.color(sys_color::background));
        m_view.paint(ui, c, true, true); // the desktop's selection always shows
    }
}
