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

        [[nodiscard]] irect dialog_client(const struct nk_rect& outer) {
            return dialog_client_at(static_cast<int>(outer.x), static_cast<int>(outer.y), static_cast<int>(outer.w) - 10,
                                    static_cast<int>(outer.h) - 29);
        }
    }

    frame_style window_look::style_of(const nkx::ui::window_view& v) const {
        return {.sizable = v.sizable || (v.maximized && v.kind == nkx::ui::frame_kind::window),
                .minimize_box = nkx::ui::has(v.buttons, nkx::ui::caption::minimize),
                .maximize_box = nkx::ui::has(v.buttons, nkx::ui::caption::maximize),
                .menu_bar = false,
                .mdi_child = false};
    }

    metrics window_look::metrics_of(const nkx::ui::window_view& v) const {
        metrics m = m_metrics;
        if (!style_of(v).sizable) {
            m.frame = 1; // a fixed frame: its outline
        }
        return m;
    }

    nkx::ui::window_layout window_look::lay_out(const nkx::ui::window_view& v, const nkx::ui::resolved_theme&) const {
        nkx::ui::window_layout out{};
        if (v.kind == nkx::ui::frame_kind::none) {
            out.client = v.bounds;
            return out;
        }
        if (v.kind == nkx::ui::frame_kind::dialog) {
            const dialog_layout l = layout_dialog(dialog_client(v.bounds));
            out.caption = l.caption.nk();
            out.title = l.title.nk();
            out.system_box = v.system_box ? l.sysmenu.nk() : nk_rect(0, 0, 0, 0);
            out.client = l.client.nk();
            return out;
        }
        const frame_style style = style_of(v);
        const metrics m = metrics_of(v);
        const frame_layout l = layout_frame(to_irect(v.bounds), style, m);
        out.caption = l.caption.nk();
        out.title = l.title.nk();
        out.system_box = v.system_box ? l.sysmenu.nk() : nk_rect(0, 0, 0, 0);
        out.minimize = l.minimize.nk();
        out.maximize = l.maximize.nk();
        out.client = l.client.nk();
        if (v.sizable) {
            out.grip = static_cast<float>(m.frame);
            out.corner = static_cast<float>(m.corner());
        }
        return out;
    }

    void window_look::frame(const nkx::canvas& c, const nkx::ui::window_view& v, const nkx::ui::window_layout&,
                            const nkx::ui::resolved_theme&) const {
        if (v.kind == nkx::ui::frame_kind::none) {
            return;
        }
        if (v.kind == nkx::ui::frame_kind::dialog) {
            paint_dialog_frame(c, *m_theme, layout_dialog(dialog_client(v.bounds)), v.title, v.active, v.system_open);
            return;
        }
        const frame_style style = style_of(v);
        const metrics m = metrics_of(v);
        part pressed = part::none;
        if (v.system_open) {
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
}
