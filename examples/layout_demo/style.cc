/**
 * @file style.cc
 * @brief "Style": a skin written into the style, temporary overrides, disabled widgets
 */

#include "windows.hh"

#include <utility>

namespace layout_demo {
    namespace {
        /// A Windows 3.1 look: written once into the context's style, it lasts until something else is written
        void apply_retro_skin(nkx::context_ref ctx) {
            constexpr nk_color face{0xC0, 0xC0, 0xC0, 0xFF};
            constexpr nk_color face_lo{0x80, 0x80, 0x80, 0xFF};
            constexpr nk_color black{0x00, 0x00, 0x00, 0xFF};
            constexpr nk_color white{0xFF, 0xFF, 0xFF, 0xFF};
            constexpr nk_color navy{0x00, 0x00, 0x80, 0xFF};

            auto& s = nkx::style(ctx);
            s.text.color = black;

            s.window.fixed_background = nkx::item(face);
            s.window.border_color = black;
            s.window.rounding = 0.0f;
            s.window.header.normal = nkx::item(face_lo);
            s.window.header.hover = nkx::item(face_lo);
            s.window.header.active = nkx::item(navy);
            s.window.header.label_normal = white;
            s.window.header.label_hover = white;
            s.window.header.label_active = white;

            s.button.normal = nkx::item(face);
            s.button.hover = nkx::item(face);
            s.button.active = nkx::item(face_lo);
            s.button.border_color = black;
            s.button.text_normal = black;
            s.button.text_hover = black;
            s.button.text_active = black;
            s.button.rounding = 0.0f;

            s.checkbox.normal = nkx::item(white);
            s.checkbox.hover = nkx::item(white);
            s.checkbox.active = nkx::item(white);
            s.checkbox.cursor_normal = nkx::item(black);
            s.checkbox.cursor_hover = nkx::item(black);
            s.checkbox.text_normal = black;
            s.checkbox.text_hover = black;
            s.checkbox.text_active = black;

            s.selectable.normal = nkx::item(face);
            s.selectable.hover = nkx::item(face);
            s.selectable.normal_active = nkx::item(navy);
            s.selectable.hover_active = nkx::item(navy);
            s.selectable.pressed_active = nkx::item(navy);
            s.selectable.text_normal = black;
            s.selectable.text_hover = black;
            s.selectable.text_normal_active = white;
            s.selectable.text_hover_active = white;

            s.slider.bar_normal = face_lo;
            s.slider.bar_hover = face_lo;
            s.slider.bar_active = face_lo;
            s.slider.bar_filled = navy;
            s.slider.cursor_normal = nkx::item(face);
            s.slider.cursor_hover = nkx::item(face);
            s.slider.cursor_active = nkx::item(face);

            s.progress.normal = nkx::item(white);
            s.progress.hover = nkx::item(white);
            s.progress.active = nkx::item(white);
            s.progress.cursor_normal = nkx::item(navy);
            s.progress.cursor_hover = nkx::item(navy);
            s.progress.cursor_active = nkx::item(navy);

            s.scrollv.normal = nkx::item(face_lo);
            s.scrollv.hover = nkx::item(face_lo);
            s.scrollv.active = nkx::item(face_lo);
            s.scrollv.cursor_normal = nkx::item(white);
            s.scrollv.cursor_hover = nkx::item(white);
            s.scrollv.cursor_active = nkx::item(face);
            s.scrollh = s.scrollv;
        }
    }

    void style_window::draw(nkx::context_ref ctx, struct nk_color& accent) {
        // A skin rewrites the style, so it is applied here, before any temporary change: a style_scope active
        // while the skin changes would restore its saved (old skin) values over the new one
        switch (std::exchange(skin_request, skin::none)) {
            case skin::retro:
                apply_retro_skin(ctx);
                accent = nkx::color(0x00, 0x00, 0x80);
                break;
            case skin::standard:
                nkx::set_theme(ctx, nkx::theme_preset::standard);
                accent = nkx::color(255, 200, 90);
                break;
            case skin::none:
                break;
        }

        // The border is drawn when the window ends, so this override must outlive the window scope:
        // declared first, it is destroyed (restored) last
        nkx::style_scope frame;
        frame.set(nkx::style(ctx).window.border_color, nk_rgb(255, 200, 90))
             .set(nkx::style(ctx).window.border, 2.0f);

        nkx_window(ctx, "Style", nkx::rect(860, 490, 410, 300), window_style) {
            heading(ctx, accent, "Skin: written once, lasts until changed");
            nkx_row(ctx, 25, 2) {
                if (nkx::button(ctx, "Retro skin")) {
                    skin_request = skin::retro; // applied next frame, outside the style_scope above
                }
                if (nkx::button(ctx, "Default skin")) {
                    skin_request = skin::standard;
                }
            }

            heading(ctx, accent, "nkx::style_scope: a danger button");
            nkx_row(ctx, 25, 2) {
                {
                    nkx::style_scope danger;   // colors become backgrounds: no nkx::item needed
                    danger.set(nkx::style(ctx).button.normal, nk_rgb(170, 40, 40))
                          .set(nkx::style(ctx).button.hover, nk_rgb(200, 50, 50))
                          .set(nkx::style(ctx).button.active, nk_rgb(130, 30, 30))
                          .set(nkx::style(ctx).button.text_normal, nk_rgb(255, 255, 255))
                          .set(nkx::style(ctx).button.text_hover, nk_rgb(255, 255, 255));
                    (void)nkx::button(ctx, "Delete");
                }
                (void)nkx::button(ctx, "Cancel");
            }

            heading(ctx, accent, "nkx_style_override: rounded and flat buttons");
            nkx_row(ctx, 25, 3) {
                nkx_style_override(nkx::style(ctx).button.rounding, 10.0f) {
                    (void)nkx::button(ctx, "Rounded");
                }
                nkx_style_override(nkx::style(ctx).button.normal, nkx::item_hide) {
                    (void)nkx::button(ctx, "Flat");
                }
                (void)nkx::button(ctx, "Normal");
            }

            heading(ctx, accent, "nkx_disabled(ctx, !can_save)");
            nkx_row(ctx, 25, nkx::fill, nkx::px(90)) {
                nkx::checkbox(ctx, can_save, "Allow saving");
                nkx_disabled(ctx, !can_save) {
                    (void)nkx::button(ctx, "Save");
                }
            }
        }
    }
}
