/**
 * @file menu_look.cc
 * @brief Windows 95's menus
 */

#include "shell/menu_look.hh"

#include "look/paint.hh"

#include <algorithm>
#include <cmath>

namespace win95::shell {
    using look::irect;
    using res::sys_color;

    namespace {
        constexpr int border = 3;        // the raised edge and a pixel of the menu's color
        constexpr int item_height = 17;  // a plain item: the font's 13 pixels and 2 above and below
        constexpr int separator = 9;
        constexpr int icon_left = 6;     // an icon from the item's left
        constexpr int icon_gap = 6;      // from the icon to the label
        // After the widest label, in popups with icons (the arrow's column): as measured on Windows 95
        constexpr int large_icon_margin = 31;
        constexpr int small_icon_margin = 25;
        constexpr int arrow_room = 20;   // the submenu arrow's column, at the right
    }

    nkx::ui::popup_style menu_look::start_menu_style() {
        return {.item_height = 32, .icon_size = 32, .band = 21};
    }

    nkx::ui::popup_style menu_look::submenu_style() {
        return {.item_height = 22, .icon_size = 16, .band = 0};
    }

    nkx::ui::menu_metrics menu_look::metrics(const nkx::ui::resolved_theme& theme, const struct nk_user_font* font) const {
        (void)theme;
        (void)font;
        return {.font = &m_theme->font().native(),
                .border = border,
                .item_height = item_height,
                .separator_height = separator,
                .label_left = 20,
                .shortcut_gap = 16,
                .right_margin = arrow_room,
                .title_padding = 6,
                .submenu_overlap = 6,
                .band = 0,
                .icon_size = 0,
                .bar_height = static_cast<float>(m_theme->appearance().menu_height),
                .bar_line = 1,
                .bar_inset = 1};
    }

    nkx::ui::menu_metrics menu_look::popup_metrics(const nkx::ui::menu_metrics& m, const nkx::ui::popup_style& style) const {
        nkx::ui::menu_metrics r = m;
        r.band = style.band;
        r.icon_size = style.icon_size;
        if (style.item_height > 0) {
            r.item_height = style.item_height;
        }
        if (style.icon_size > 0) {
            r.label_left = icon_left + style.icon_size + icon_gap;
            r.right_margin = style.icon_size >= 32 ? large_icon_margin : small_icon_margin;
        }
        return r;
    }

    void menu_look::popup(const nkx::canvas& c, const nkx::ui::popup_view& v, const nkx::ui::menu_metrics& m,
                          const nkx::ui::resolved_theme& theme) const {
        (void)theme;
        const look::theme& t = *m_theme;
        const irect bounds = irect::of(v.bounds);
        look::fill(c, bounds, t.color(sys_color::menu));
        look::draw_edge(c, t, bounds, look::edge::window);

        // The band: the banner at its bottom, its color above
        if (m.band > 0) {
            const irect band{bounds.x + border, bounds.y + border, static_cast<int>(m.band), bounds.h - 2 * border};
            look::fill(c, band, t.banner_fill());
            const auto& banner = t.banner();
            const int h = std::min(band.h, banner.height());
            c.image(nk_rect(static_cast<float>(band.x), static_cast<float>(band.bottom() - h),
                            static_cast<float>(banner.width()), static_cast<float>(h)),
                    banner.sub_image(nk_rect(0, static_cast<float>(banner.height() - h),
                                             static_cast<float>(banner.width()), static_cast<float>(h))));
        }

        const nkx::sdlpp::font& font = t.font();
        const int fh = static_cast<int>(font.native().height);
        const int icon = static_cast<int>(m.icon_size);
        for (const nkx::ui::item_view& it : v.items) {
            const irect r = irect::of(it.bounds);
            if (it.kind == nkx::ui::item_kind::separator) {
                const int y = r.y + r.h / 2 - 2;
                look::fill(c, {r.x, y, r.w, 1}, t.color(sys_color::button_shadow));
                look::fill(c, {r.x, y + 1, r.w, 1}, t.color(sys_color::button_highlight));
                continue;
            }
            // The highlight: the whole item; a small-icon item's leaves a pixel above and below
            if (it.highlighted) {
                const irect lit = icon > 0 && icon < 32 ? irect{r.x, r.y + 1, r.w, r.h - 2} : r;
                look::fill(c, lit, t.color(sys_color::highlight));
            }
            if (it.icon != nullptr && icon > 0) {
                c.image(nk_rect(static_cast<float>(r.x + icon_left), static_cast<float>(r.y + (r.h - icon) / 2),
                                static_cast<float>(icon), static_cast<float>(icon)),
                        *it.icon);
            }
            const int x = static_cast<int>(v.label_x);
            const int y = r.y + (r.h - fh) / 2;
            const struct nk_color ink = it.highlighted ? t.color(sys_color::highlight_text) : t.color(sys_color::menu_text);
            if (it.grayed) {
                // Embossed: a white copy a pixel down and right, the gray text over it (not when highlighted)
                if (!it.highlighted) {
                    look::text(c, font, it.label, x + 1, y + 1, t.color(sys_color::button_highlight));
                }
                look::text(c, font, it.label, x, y, t.color(sys_color::gray_text));
            } else {
                look::text(c, font, it.label, x, y, ink);
            }
            if (!it.shortcut.empty()) {
                look::text(c, font, it.shortcut, static_cast<int>(v.shortcut_x), y, it.grayed ? t.color(sys_color::gray_text) : ink);
            }
            if (it.kind == nkx::ui::item_kind::submenu) {
                // Marlett's arrow: a triangle 4 pixels wide, 7 high, pointing right
                const int ax = r.right() - 10;
                const int ay = y + 2;
                for (int i = 0; i < 4; ++i) {
                    look::fill(c, {ax + i, ay + i, 1, 7 - 2 * i}, it.grayed ? t.color(sys_color::gray_text) : ink);
                }
            }
        }
    }

    void menu_look::bar(const nkx::canvas& c, struct nk_rect bounds, const nkx::ui::menu_metrics&,
                        const nkx::ui::resolved_theme&) const {
        // The menu color, its last row too (Windows 95's bar has no line under it)
        look::fill(c, irect::of(bounds), m_theme->color(sys_color::menu));
    }

    void menu_look::bar_title(const nkx::canvas& c, const nkx::ui::title_view& v, const nkx::ui::menu_metrics& m,
                              const nkx::ui::resolved_theme& theme) const {
        (void)theme;
        const look::theme& t = *m_theme;
        const irect r = irect::of(v.bounds);
        if (v.open) {
            look::fill(c, r, t.color(sys_color::highlight));
        }
        const int fh = static_cast<int>(t.font().native().height);
        look::text(c, t.font(), v.text, r.x + static_cast<int>(m.title_padding), r.y + (r.h - fh) / 2,
                   v.open ? t.color(sys_color::highlight_text) : t.color(sys_color::menu_text));
    }
}
