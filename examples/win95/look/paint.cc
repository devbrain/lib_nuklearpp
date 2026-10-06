/**
 * @file paint.cc
 * @brief Windows 95's drawing primitives
 */

#include "look/paint.hh"

#include <cmath>

namespace win95::look {
    using res::sys_color;

    void draw_edge(const nkx::canvas& c, const theme& t, irect r, edge e) {
        const struct nk_color hi = t.color(sys_color::button_highlight);
        const struct nk_color light = t.color(sys_color::light_3d);
        const struct nk_color shadow = t.color(sys_color::button_shadow);
        const struct nk_color dark = t.color(sys_color::dark_shadow_3d);
        switch (e) {
            case edge::button:
                frame(c, r, hi, dark);
                frame(c, r.inset(1), light, shadow);
                break;
            case edge::button_pressed:
                frame(c, r, dark, hi);
                frame(c, r.inset(1), shadow, light);
                break;
            case edge::window:
                frame(c, r, light, dark);
                frame(c, r.inset(1), hi, shadow);
                break;
            case edge::sunken:
                frame(c, r, shadow, hi);
                frame(c, r.inset(1), dark, light);
                break;
        }
    }

    void thin_sunken(const nkx::canvas& c, const theme& t, irect r) {
        frame(c, r, t.color(sys_color::button_shadow), t.color(sys_color::button_highlight));
    }

    void glyph(const nkx::canvas& c, const theme& t, int size, char g, irect inner, struct nk_color color) {
        size = theme::marlett_size(size);
        const struct nk_user_font& f = t.marlett(size).native();
        const char s[1] = {g};
        const int w = static_cast<int>(f.width(f.userdata, f.height, s, 1));
        const int h = static_cast<int>(std::lround(f.height));
        // Every glyph's cell is the em, centered (hinting leaves their advances a pixel apart, which mustn't move
        // the parts of a radio button); nkx sets the baseline at the line's height from its top, Windows at the
        // em's bottom
        const int x = inner.x + (inner.w - size) / 2;
        const int y = inner.y + (inner.h - size) / 2 + (size - h);
        c.text({.font = &f}, nk_rect(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w + 1),
                                     static_cast<float>(h)),
               color, std::string_view(s, 1));
    }

    void embossed_glyph(const nkx::canvas& c, const theme& t, int size, char g, irect inner) {
        glyph(c, t, size, g, {inner.x + 1, inner.y + 1, inner.w, inner.h}, t.color(sys_color::button_highlight));
        glyph(c, t, size, g, inner, t.color(sys_color::button_shadow));
    }

    void caption_button(const nkx::canvas& c, const theme& t, irect r, char g, bool pressed, bool disabled) {
        fill(c, r, t.color(sys_color::button_face));
        draw_edge(c, t, r, pressed ? edge::button_pressed : edge::button);
        const int shift = pressed ? 1 : 0;
        const irect inner{r.x + 2 + shift, r.y + 2 + shift, r.w - 4, r.h - 4};
        if (disabled) {
            embossed_glyph(c, t, 10, g, inner);
        } else {
            glyph(c, t, 10, g, inner, t.color(sys_color::button_text));
        }
    }
}
