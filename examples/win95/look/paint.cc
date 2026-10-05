/**
 * @file paint.cc
 * @brief Windows 95's drawing primitives
 */

#include "look/paint.hh"

#include <nuklearpp/ui/menu.hh>

namespace win95::look {
    using res::sys_color;

    void fill(const nkx::canvas& c, irect r, struct nk_color color) {
        if (r.w > 0 && r.h > 0) {
            c.fill_rect(r.nk(), color);
        }
    }

    void frame(const nkx::canvas& c, irect r, struct nk_color top_left, struct nk_color bottom_right) {
        fill(c, {r.x, r.y, r.w - 1, 1}, top_left);
        fill(c, {r.x, r.y + 1, 1, r.h - 2}, top_left);
        fill(c, {r.right() - 1, r.y, 1, r.h}, bottom_right);
        fill(c, {r.x, r.bottom() - 1, r.w - 1, 1}, bottom_right);
    }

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

    void text(const nkx::canvas& c, const nkx::sdlpp::font& font, std::string_view text, int x, int y,
              struct nk_color color) {
        nkx::ui::draw_mnemonic_text(c, &font.native(), text, nk_vec2(static_cast<float>(x), static_cast<float>(y)), color);
    }

    int text_width(const nkx::sdlpp::font& font, std::string_view text) {
        return static_cast<int>(nkx::ui::mnemonic_text_width(&font.native(), text));
    }

    void focus_rect(const nkx::canvas& c, irect r, struct nk_color color) {
        const auto dot = [&](int x, int y) {
            if (((x + y) & 1) == 0) {
                c.fill_rect(nk_rect(static_cast<float>(x), static_cast<float>(y), 1, 1), color);
            }
        };
        for (int x = r.x; x < r.right(); ++x) {
            dot(x, r.y);
            dot(x, r.bottom() - 1);
        }
        for (int y = r.y + 1; y < r.bottom() - 1; ++y) {
            dot(r.x, y);
            dot(r.right() - 1, y);
        }
    }
}
