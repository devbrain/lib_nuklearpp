/**
 * @file menu_look.cc
 * @brief Windows 3.1's menus as a toolkit painter
 */

#include "look/menu_look.hh"

#include "look/paint.hh"

namespace win311::look {
    namespace {
        [[nodiscard]] irect pixels(struct nk_rect r) {
            return {static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.w), static_cast<int>(r.h)};
        }
    }

    nkx::ui::menu_metrics menu_look::metrics(const nkx::ui::resolved_theme&, const struct nk_user_font*) const {
        const int check = m_theme->bitmap(obm::check).width();
        const int unit = average_char_width(m_theme->system_font());
        return {.font = &m_theme->system_font().native(),
                .border = 1,
                .item_height = static_cast<float>(m_bar_height),
                .separator_height = 7,
                .label_left = static_cast<float>(check + 1),
                .shortcut_gap = static_cast<float>(unit),
                .right_margin = static_cast<float>(check),
                .title_padding = static_cast<float>(unit),
                .submenu_overlap = 0,
                .band = 0,
                .icon_size = 0,
                .bar_height = static_cast<float>(m_bar_height),
                .bar_line = 1,
                .bar_inset = 0,
                .bar_overlap = 1};
    }

    void menu_look::popup(const nkx::canvas& c, const nkx::ui::menu_popup_view& v, const nkx::ui::menu_metrics&,
                          const nkx::ui::resolved_theme&) const {
        using res::sys_color;
        const theme& t = *m_theme;
        const nkx::sdlpp::font& font = t.system_font();
        const irect outer = pixels(v.bounds);
        fill(c, outer.inset(1), t.color(sys_color::menu));
        outline(c, outer, t.color(sys_color::window_frame));
        const int label_x = static_cast<int>(v.label_x);
        const int shortcut_x = static_cast<int>(v.shortcut_x);
        for (const nkx::ui::menu_item_view& it : v.items) {
            const irect r = pixels(it.bounds);
            if (it.kind == nkx::ui::menu_item_kind::separator) {
                fill(c, {r.x, r.y + 3, r.w, 1}, t.color(sys_color::window_frame));
                continue;
            }
            if (it.highlighted) {
                fill(c, r, t.color(sys_color::highlight));
            }
            const struct nk_color ink = it.highlighted ? t.color(sys_color::highlight_text)
                                      : it.grayed      ? t.color(sys_color::gray_text)
                                                       : t.color(sys_color::menu_text);
            text(c, font, it.label, label_x, r.y, ink);
            if (!it.shortcut.empty()) {
                text(c, font, it.shortcut, shortcut_x, r.y, ink);
            }
            if (it.checked) {
                check_mark(c, t, r.x + 1, r.y + (r.h - t.check_mask().height()) / 2, ink);
            }
            if (it.highlighted && it.grayed) {
                // Grayed text on the highlight: USER's GrayString, the text through a 50% pattern
                halftone(c, t, r, t.color(sys_color::highlight));
            }
        }
    }

    float menu_look::title_width(const nkx::ui::menu_metrics&, std::string_view text) const {
        // The text's width in average characters, rounded, and one on each side
        const nkx::sdlpp::font& font = m_theme->system_font();
        const int unit = average_char_width(font);
        return static_cast<float>(((text_width(font, text) + unit / 2) / unit + 2) * unit);
    }

    void menu_look::bar(const nkx::canvas& c, struct nk_rect bounds, const nkx::ui::menu_metrics& m,
                        const nkx::ui::resolved_theme&) const {
        using res::sys_color;
        const irect r = pixels(bounds);
        const int h = static_cast<int>(m.bar_height);
        fill(c, {r.x, r.y, r.w, h}, m_theme->color(sys_color::menu));
        fill(c, {r.x, r.y + h, r.w, 1}, m_theme->color(sys_color::window_frame));
    }

    void menu_look::bar_title(const nkx::canvas& c, const nkx::ui::menu_title_view& v, const nkx::ui::menu_metrics& m,
                              const nkx::ui::resolved_theme&) const {
        using res::sys_color;
        const theme& t = *m_theme;
        const irect r = pixels(v.bounds);
        if (v.open) {
            fill(c, r, t.color(sys_color::highlight));
        }
        text(c, t.system_font(), v.text, r.x + static_cast<int>(m.title_padding), r.y,
             t.color(v.open ? sys_color::highlight_text : sys_color::menu_text));
    }
}
