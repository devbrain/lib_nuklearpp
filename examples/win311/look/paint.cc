/**
 * @file paint.cc
 * @brief Windows 3.1's drawing primitives
 */

#include "look/paint.hh"

#include <algorithm>

namespace win311::look {
    void sizing_frame(const nkx::canvas& c, irect outer, int thickness, int corner, struct nk_color border,
                      struct nk_color line) {
        // The border band, then the lines over it
        fill(c, {outer.x, outer.y, outer.w, thickness}, border);
        fill(c, {outer.x, outer.bottom() - thickness, outer.w, thickness}, border);
        fill(c, {outer.x, outer.y + thickness, thickness, outer.h - 2 * thickness}, border);
        fill(c, {outer.right() - thickness, outer.y + thickness, thickness, outer.h - 2 * thickness}, border);
        outline(c, outer, line);
        outline(c, outer.inset(thickness - 1), line);
        // Notches: across the top and bottom bands `corner` pixels in from each side, across the side bands `corner`
        // pixels in from the top and bottom
        for (const int x : {outer.x + corner, outer.right() - 1 - corner}) {
            fill(c, {x, outer.y, 1, thickness}, line);
            fill(c, {x, outer.bottom() - thickness, 1, thickness}, line);
        }
        for (const int y : {outer.y + corner, outer.bottom() - 1 - corner}) {
            fill(c, {outer.x, y, thickness, 1}, line);
            fill(c, {outer.right() - thickness, y, thickness, 1}, line);
        }
    }

    void bitmap(const nkx::canvas& c, const theme& t, obm which, int x, int y) {
        const nkx::sdlpp::texture& tex = t.bitmap(which);
        c.image(nk_rect(static_cast<float>(x), static_cast<float>(y), static_cast<float>(tex.width()),
                        static_cast<float>(tex.height())),
                tex.image());
    }

    void bitmap_part(const nkx::canvas& c, const theme& t, obm which, irect source, int x, int y, bool inverted) {
        c.image(nk_rect(static_cast<float>(x), static_cast<float>(y), static_cast<float>(source.w),
                        static_cast<float>(source.h)),
                (inverted ? t.inverted(which) : t.bitmap(which)).sub_image(source.nk()));
    }

    void check_mark(const nkx::canvas& c, const theme& t, int x, int y, struct nk_color color) {
        const nkx::sdlpp::texture& mask = t.check_mask();
        c.image(nk_rect(static_cast<float>(x), static_cast<float>(y), static_cast<float>(mask.width()),
                        static_cast<float>(mask.height())),
                mask.image(), color);
    }

    struct nk_color inverse(struct nk_color color) {
        res::rgba_image one{1, 1, {color.r, color.g, color.b, 255}};
        const res::rgba_image out = vga_inverted(one);
        return nk_rgb(out.pixels[0], out.pixels[1], out.pixels[2]);
    }

    irect icon_title(const nkx::canvas& c, const theme& t, std::string_view title, int center_x, int top, int max_width,
                     bool wrap, bool selected, struct nk_color text_color) {
        const nkx::sdlpp::font& font = t.icon_font();
        const std::vector<std::string> lines = wrap ? wrap_title(font, title, max_width)
                                                    : std::vector<std::string>{std::string(title)};
        const int line_height = static_cast<int>(font.height());
        int widest = 0;
        for (const auto& l : lines) {
            widest = std::max(widest, wincommon::look::raw_text_width(font, l));
        }
        // The highlight: 2 pixels around the text horizontally, 1 above and below
        const irect box{center_x - (widest + 4) / 2, top, widest + 4, static_cast<int>(lines.size()) * line_height + 2};
        if (selected) {
            fill(c, box, t.color(res::sys_color::highlight));
        }
        const struct nk_color color = selected ? t.color(res::sys_color::highlight_text) : text_color;
        for (std::size_t i = 0; i < lines.size(); ++i) {
            const int w = wincommon::look::raw_text_width(font, lines[i]);
            c.text({.font = &font.native()},
                   nk_rect(static_cast<float>(center_x - w / 2), static_cast<float>(top + static_cast<int>(i) * line_height),
                           static_cast<float>(w + 1), static_cast<float>(line_height)),
                   color, lines[i]);
        }
        return box;
    }
}
