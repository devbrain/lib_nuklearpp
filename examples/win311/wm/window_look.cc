/**
 * @file window_look.cc
 * @brief Windows 3.1's frames for the toolkit's framed windows
 */

#include "wm/window_look.hh"

namespace win311::wm {
    namespace {
        [[nodiscard]] irect to_irect(const struct nk_rect& r) {
            return {static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.w), static_cast<int>(r.h)};
        }

        // A child's icon (Program Manager's group icons): the icon 2 pixels in from its place, its title 2 pixels
        // under it centered on its column 15, wrapped to the icon spacing less 8 (as USER draws a minimized window's)
        constexpr int icon_size = 32;
        constexpr int icon_inset = 2;
        constexpr int title_gap = 2;
        constexpr int title_center = 15;

        [[nodiscard]] irect dialog_client(const struct nk_rect& outer) {
            return dialog_client_at(static_cast<int>(outer.x), static_cast<int>(outer.y), static_cast<int>(outer.w) - 10,
                                    static_cast<int>(outer.h) - 29);
        }
    }

    frame_style window_look::style_of(const nkx::ui::frame_view& v) const {
        return {.sizable = v.sizable || (v.maximized && v.kind == nkx::ui::frame_kind::window),
                .minimize_box = nkx::ui::has(v.buttons, nkx::ui::caption_buttons::minimize),
                .maximize_box = nkx::ui::has(v.buttons, nkx::ui::caption_buttons::maximize),
                .menu_bar = false,
                .mdi_child = v.kind == nkx::ui::frame_kind::child}; // (the small system menu box)
    }

    metrics window_look::metrics_of(const nkx::ui::frame_view& v) const {
        metrics m = m_metrics;
        if (!style_of(v).sizable) {
            m.frame = 1; // a fixed frame: its outline
        }
        return m;
    }

    nkx::ui::frame_layout window_look::lay_out(const nkx::ui::frame_view& v, const nkx::ui::resolved_theme&) const {
        nkx::ui::frame_layout out{};
        if (v.kind == nkx::ui::frame_kind::none) {
            out.client = v.bounds;
            return out;
        }
        if (v.kind == nkx::ui::frame_kind::dialog) {
            const dialog_layout l = layout_dialog(dialog_client(v.bounds));
            out.caption = l.caption;
            out.title = l.title;
            out.system_box = v.system_box ? nkx::rect(l.sysmenu) : nkx::rect{};
            out.client = l.client;
            return out;
        }
        const frame_style style = style_of(v);
        const metrics m = metrics_of(v);
        const frame_layout l = layout_frame(to_irect(v.bounds), style, m);
        out.caption = l.caption;
        out.title = l.title;
        out.system_box = v.system_box ? nkx::rect(l.sysmenu) : nkx::rect{};
        out.minimize = l.minimize;
        out.maximize = l.maximize;
        out.client = l.client;
        if (v.sizable) {
            out.grip = static_cast<float>(m.frame);
            out.corner = static_cast<float>(m.corner());
        }
        return out;
    }

    nkx::ui::frame_layout window_look::lay_out_icon(const nkx::ui::frame_view& v, const nkx::ui::resolved_theme&) const {
        nkx::ui::frame_layout out{};
        const irect b = to_irect(v.bounds);
        out.system_box = irect{b.x + icon_inset, b.y + icon_inset, icon_size, icon_size};
        return out;
    }

    void window_look::icon(const nkx::canvas& c, const nkx::ui::frame_view& v, const nkx::ui::frame_layout& l,
                           const nkx::ui::resolved_theme&) const {
        const look::theme& t = *m_theme;
        const irect icon = to_irect(l.system_box);
        if (v.icon != nullptr) {
            c.image(icon, *v.icon);
        }
        look::icon_title(c, t, v.title, icon.x + title_center, icon.bottom() + title_gap,
                         t.settings().icon_spacing - 8, t.settings().icon_title_wrap, v.active,
                         t.color(res::sys_color::window_text));
    }

    nkx::ui::frame_layout window_look::lay_out_bar_controls(const nkx::ui::frame_view& v,
                                                            const nkx::ui::resolved_theme&) const {
        // A maximized child: no frame; its system menu box at the menu bar's left, its restore button at its right
        // (Windows 3.1 shows no minimize button there)
        nkx::ui::frame_layout out{};
        out.client = v.bounds;
        if (!v.menu_bar) {
            return out;
        }
        const irect bar = to_irect(*v.menu_bar);
        const metrics m = m_metrics;
        out.system_box = v.system_box ? nkx::rect(irect{bar.x, bar.y, m.box, m.bar}) : nkx::rect{};
        if (nkx::ui::has(v.buttons, nkx::ui::caption_buttons::maximize)) {
            out.maximize = irect{bar.right() - m.button, bar.y, m.button, m.bar};
        }
        return out;
    }

    void window_look::bar_controls(const nkx::canvas& c, const nkx::ui::frame_view& v, const nkx::ui::frame_layout& l,
                                   const nkx::ui::resolved_theme&) const {
        const look::theme& t = *m_theme;
        const metrics m = m_metrics;
        if (l.system_box.w > 0) {
            const irect box = to_irect(l.system_box);
            look::bitmap_part(c, t, look::obm::sysmenu, {m.box, 0, m.box, m.bar}, box.x, box.y, v.system_menu_open);
        }
        if (l.maximize.w > 0) {
            const irect restore = to_irect(l.maximize);
            const bool down = v.pressed == nkx::ui::frame_part::maximize;
            look::bitmap(c, t, down ? look::obm::restore_pressed : look::obm::restore, restore.x, restore.y);
        }
    }

    void window_look::frame(const nkx::canvas& c, const nkx::ui::frame_view& v, const nkx::ui::frame_layout&,
                            const nkx::ui::resolved_theme&) const {
        if (v.kind == nkx::ui::frame_kind::none) {
            return;
        }
        if (v.kind == nkx::ui::frame_kind::dialog) {
            paint_dialog_frame(c, *m_theme, layout_dialog(dialog_client(v.bounds)), v.title, v.active, v.system_menu_open);
            return;
        }
        const frame_style style = style_of(v);
        const metrics m = metrics_of(v);
        part pressed = part::none;
        if (v.system_menu_open) {
            pressed = part::sysmenu;
        } else if (v.pressed == nkx::ui::frame_part::minimize) {
            pressed = part::minimize;
        } else if (v.pressed == nkx::ui::frame_part::maximize) {
            pressed = part::maximize;
        }
        paint_frame(c, *m_theme, layout_frame(to_irect(v.bounds), style, m), style, m,
                    {.title = v.title, .active = v.active, .maximized = v.maximized, .pressed = pressed});
    }

    void window_look::outline(const nkx::canvas& c, struct nk_rect bounds, const nkx::ui::resolved_theme&) const {
        look::halftone_frame(c, *m_theme, to_irect(bounds), m_metrics.frame);
    }

    nkx::ui::icon_slot_metrics window_look::icon_slots(const nkx::ui::resolved_theme&) const {
        const res::system_settings& s = m_theme->settings();
        return {.cell = nkx::size(s.icon_spacing, s.icon_vertical_spacing), .icon = nkx::size(icon_size, icon_size)};
    }
}
