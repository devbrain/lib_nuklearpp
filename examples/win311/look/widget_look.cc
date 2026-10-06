/**
 * @file widget_look.cc
 * @brief Windows 3.1's containers and lists
 */

#include "look/widget_look.hh"

#include "look/paint.hh"

namespace win311::look {
    using res::sys_color;

    nkx::ui::icon_view_metrics widget_look::icon_view(const nkx::ui::resolved_theme&, const struct nk_user_font*) const {
        return {.font = &m_theme->icon_font().native(), .title_pad_x = 2, .title_pad_y = 2};
    }

    std::vector<std::string> widget_look::icon_title_lines(const struct nk_user_font*, std::string_view title,
                                                           float width, bool wrap) const {
        return wrap ? wrap_title(m_theme->icon_font(), title, static_cast<int>(width))
                    : std::vector<std::string>{std::string(title)};
    }

    void widget_look::icon_item(const nkx::canvas& c, const nkx::ui::icon_item_view& v,
                                const nkx::ui::resolved_theme&) const {
        const theme& t = *m_theme;
        if (v.image != nullptr) {
            c.image(v.icon, *v.image);
        }
        if (v.overlay != nullptr) {
            c.image(v.icon, *v.overlay);
        }
        const bool lit = v.selected && v.active;
        if (lit) {
            fill(c, {static_cast<int>(v.title.x), static_cast<int>(v.title.y), static_cast<int>(v.title.w),
                     static_cast<int>(v.title.h)},
                 t.color(sys_color::highlight));
        }
        const nkx::sdlpp::font& font = t.icon_font();
        const int line_height = static_cast<int>(font.height());
        const struct nk_color ink = lit ? t.color(sys_color::highlight_text)
                                        : v.text.value_or(t.color(sys_color::window_text));
        const int center = static_cast<int>(v.center_x);
        int y = static_cast<int>(v.title.y);
        for (const std::string& line : v.lines) {
            const int w = static_cast<int>(theme::text_width(font, line)); // raw: titles have no mnemonics
            c.text({.font = &font.native()},
                   nk_rect(static_cast<float>(center - w / 2), static_cast<float>(y), static_cast<float>(w + 1),
                           static_cast<float>(line_height)),
                   ink, line);
            y += line_height;
        }
    }
}
