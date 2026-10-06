/**
 * @file widget_look.cc
 * @brief Windows 95's containers and lists
 */

#include "look/widget_look.hh"

#include "look/paint.hh"

#include <cmath>

namespace win95::look {
    using res::sys_color;

    nkx::ui::icon_view_metrics widget_look::icon_view(const nkx::ui::resolved_theme&, const struct nk_user_font*) const {
        return {.font = &m_theme->font().native(), .title_pad_x = 3, .title_pad_y = 0};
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
        const irect title = irect::of(v.title);
        if (v.selected) {
            fill(c, title, t.color(v.active ? sys_color::highlight : sys_color::button_face));
        }
        const struct nk_color ink = v.selected && v.active ? t.color(sys_color::highlight_text)
                                                           : v.text.value_or(t.color(sys_color::window_text));
        const nkx::sdlpp::font& font = t.font();
        const int fh = static_cast<int>(font.native().height);
        int y = title.y;
        for (const std::string& line : v.lines) {
            const int w = text_width(font, line);
            c.text({.font = &font.native()},
                   nk_rect(static_cast<float>(static_cast<int>(v.center_x) - w / 2), static_cast<float>(y),
                           static_cast<float>(w + 1), static_cast<float>(fh)),
                   ink, line);
            y += fh;
        }
        if (v.focused && v.active) {
            focus_rect(c, title, inverse_of(t.color(sys_color::highlight)));
        }
    }
}
