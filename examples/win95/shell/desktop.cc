/**
 * @file desktop.cc
 * @brief The desktop
 */

#include "shell/desktop.hh"

#include <nuklearpp/input.hh>

#include <algorithm>

namespace win95::shell {
    using look::irect;
    using res::sys_color;

    namespace {
        constexpr int icon_size = 32;
        constexpr int icon_top = 2;     // an icon from its cell's top
        constexpr int title_gap = 4;    // from the icon to its title's text
        constexpr int title_pad = 3;    // the title's rectangle around its text, left and right
        constexpr int title_margin = 2; // a title's width: the cell's, less this on each side

        /// The text color for titles on the desktop's color: white on a dark one, black on a light one
        [[nodiscard]] struct nk_color title_ink(struct nk_color background) {
            const int luma = background.r * 30 + background.g * 59 + background.b * 11;
            return luma < 128 * 100 ? nk_rgb(255, 255, 255) : nk_rgb(0, 0, 0);
        }
    }

    std::vector<std::string> wrap_title(const nkx::sdlpp::font& font, std::string_view title, int width) {
        std::vector<std::string> out;
        std::string line;
        std::size_t at = 0;
        while (at < title.size()) {
            const std::size_t space = title.find(' ', at);
            const std::string_view word = title.substr(at, space == std::string_view::npos ? std::string_view::npos
                                                                                         : space - at);
            const std::string tried = line.empty() ? std::string(word) : line + " " + std::string(word);
            if (!line.empty() && look::text_width(font, tried) > width) {
                out.push_back(line);
                line = std::string(word);
            } else {
                line = tried;
            }
            if (space == std::string_view::npos) {
                break;
            }
            at = space + 1;
        }
        if (!line.empty() || out.empty()) {
            out.push_back(line);
        }
        return out;
    }

    desktop::desktop(const look::theme& t, std::vector<res::desktop_object> objects, irect work_area)
        : m_theme(&t),
          m_objects(std::move(objects)),
          m_area(work_area) {
        const int width = t.appearance().icon_spacing - 2 * title_margin;
        for (const res::desktop_object& o : m_objects) {
            m_lines.push_back(wrap_title(t.font(), o.name, width));
        }
    }

    irect desktop::icon_rect(std::size_t i) const {
        const res::appearance& a = m_theme->appearance();
        const int rows = std::max(1, m_area.h / a.icon_vertical_spacing);
        const int col = static_cast<int>(i) / rows;
        const int row = static_cast<int>(i) % rows;
        return {m_area.x + col * a.icon_spacing + (a.icon_spacing - icon_size) / 2,
                m_area.y + row * a.icon_vertical_spacing + icon_top, icon_size, icon_size};
    }

    irect desktop::title_rect(std::size_t i) const {
        const irect icon = icon_rect(i);
        const auto& font = m_theme->font();
        int w = 0;
        for (const std::string& line : m_lines[i]) {
            w = std::max(w, look::text_width(font, line));
        }
        const int fh = static_cast<int>(font.native().height);
        const int center = icon.x + icon.w / 2;
        w += 2 * title_pad;
        return {center - w / 2, icon.bottom() + title_gap, w, fh * static_cast<int>(m_lines[i].size())};
    }

    std::optional<std::size_t> desktop::update(nkx::ui::context& ui) {
        const auto in = nkx::input(ui);
        const struct nk_vec2 p = in.mouse_position();
        const bool press = in.pressed(nkx::mouse_button::left) || in.pressed(nkx::mouse_button::right);
        const bool twice = in.pressed(nkx::mouse_button::double_click);
        if ((!press && !twice) || nkx::ui::covered(ui, window_name, p) || !m_area.contains(p)) {
            return std::nullopt;
        }
        for (std::size_t i = 0; i < m_objects.size(); ++i) {
            if (icon_rect(i).contains(p) || title_rect(i).contains(p)) {
                m_selected = i;
                return twice ? std::optional(i) : std::nullopt;
            }
        }
        m_selected.reset(); // a press on the bare desktop
        return std::nullopt;
    }

    void desktop::paint(nkx::context_ref ctx) const {
        const look::theme& t = *m_theme;
        const nkx::canvas c(ctx);
        const struct nk_color background = t.color(sys_color::background);
        look::fill(c, {0, 0, t.screen_width(), t.screen_height()}, background);
        const auto& font = t.font();
        const int fh = static_cast<int>(font.native().height);
        for (std::size_t i = 0; i < m_objects.size(); ++i) {
            const res::desktop_object& o = m_objects[i];
            const bool selected = m_selected == i;
            const irect r = icon_rect(i);
            const auto& image = selected ? t.selected_icon(o.icon, icon_size) : t.icon(o.icon, icon_size);
            c.image(r.nk(), image.image());
            if (o.shortcut) {
                c.image(r.nk(), t.shortcut_arrow(icon_size).image());
            }
            // The title: on the desktop's color, or highlighted with the focus rectangle when selected
            const irect title = title_rect(i);
            look::fill(c, title, selected ? t.color(sys_color::highlight) : background);
            const struct nk_color ink = selected ? t.color(sys_color::highlight_text) : title_ink(background);
            int y = title.y;
            for (const std::string& line : m_lines[i]) {
                const int w = look::text_width(font, line);
                c.text({.font = &font.native()},
                       nk_rect(static_cast<float>(r.x + r.w / 2 - w / 2), static_cast<float>(y), static_cast<float>(w + 1),
                               static_cast<float>(fh)),
                       ink, line);
                y += fh;
            }
            if (selected) {
                look::focus_rect(c, title, look::inverse_of(t.color(sys_color::highlight)));
            }
        }
    }
}
