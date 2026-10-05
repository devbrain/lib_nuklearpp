/**
 * @file paint.cc
 * @brief Windows 3.1's drawing primitives
 */

#include "look/paint.hh"

#include <algorithm>

namespace win311::look {
    namespace {
        /// The text without mnemonic marks, and the index of the underlined character (or npos)
        struct plain_text {
            std::string text;
            std::size_t underline{std::string::npos};
        };

        [[nodiscard]] plain_text strip_mnemonic(std::string_view s) {
            plain_text out;
            for (std::size_t i = 0; i < s.size(); ++i) {
                if (s[i] == '&' && i + 1 < s.size()) {
                    ++i;
                    if (s[i] != '&' && out.underline == std::string::npos) {
                        out.underline = out.text.size();
                    }
                }
                out.text += s[i];
            }
            return out;
        }

        [[nodiscard]] int width_of(const nkx::sdlpp::font& font, std::string_view s) {
            return static_cast<int>(theme::text_width(font, s) + 0.5f);
        }
    }

    void fill(const nkx::canvas& c, irect r, struct nk_color color) {
        if (!r.empty()) {
            c.fill_rect(r.nk(), color);
        }
    }

    void outline(const nkx::canvas& c, irect r, struct nk_color color) {
        fill(c, {r.x, r.y, r.w, 1}, color);
        fill(c, {r.x, r.bottom() - 1, r.w, 1}, color);
        fill(c, {r.x, r.y + 1, 1, r.h - 2}, color);
        fill(c, {r.right() - 1, r.y + 1, 1, r.h - 2}, color);
    }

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

    void focus_rect(const nkx::canvas& c, irect r, struct nk_color color) {
        if (r.w <= 0 || r.h <= 0) {
            return;
        }
        const auto dot = [&](int x, int y) {
            if (((x + y) & 1) == 0) {
                c.fill_rect(nk_rect(static_cast<float>(x), static_cast<float>(y), 1, 1), color);
            }
        };
        for (int x = r.x + 1; x < r.right() - 1; ++x) { // no strip has the corners (measured from Windows 3.1)
            dot(x, r.y);
            dot(x, r.bottom() - 1);
        }
        for (int y = r.y + 1; y < r.bottom() - 1; ++y) {
            dot(r.x, y);
            dot(r.right() - 1, y);
        }
    }

    struct nk_color inverse(struct nk_color color) {
        res::rgba_image one{1, 1, {color.r, color.g, color.b, 255}};
        const res::rgba_image out = vga_inverted(one);
        return nk_rgb(out.pixels[0], out.pixels[1], out.pixels[2]);
    }

    void halftone(const nkx::canvas& c, const theme& t, irect r, struct nk_color color) {
        const irect clipped = irect::intersection(r, {0, 0, screen_width, screen_height});
        if (!clipped.empty()) {
            c.image(clipped.nk(), t.halftone(clipped.nk()), color);
        }
    }

    void text(const nkx::canvas& c, const nkx::sdlpp::font& font, std::string_view s, int x, int y,
              struct nk_color color) {
        const plain_text plain = strip_mnemonic(s);
        const int w = width_of(font, plain.text);
        const int h = static_cast<int>(font.height());
        c.text({.font = &font.native()}, nk_rect(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w + 1),
                                                 static_cast<float>(h)),
               color, plain.text);
        if (plain.underline != std::string::npos) {
            const int ux = x + width_of(font, std::string_view(plain.text).substr(0, plain.underline));
            // GDI's underline: a row under the baseline (ascent + 1), as wide as the letter's cell (emboldened, a
            // pixel more: the overhang)
            const int uw = width_of(font, std::string_view(plain.text).substr(plain.underline, 1)) +
                           (font.is_synthetic_bold() ? 1 : 0);
            fill(c, {ux, y + static_cast<int>(font.ascent()) + 1, uw, 1}, color);
        }
    }

    int text_width(const nkx::sdlpp::font& font, std::string_view s) {
        return width_of(font, strip_mnemonic(s).text);
    }

    int average_char_width(const nkx::sdlpp::font& font) {
        return (width_of(font, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") + 26) / 52;
    }

    void halftone_frame(const nkx::canvas& c, const theme& t, irect r, int thickness) {
        const auto band = [&](irect b) { halftone(c, t, b, nk_rgb(0, 0, 0)); };
        band({r.x, r.y, r.w, thickness});
        band({r.x, r.bottom() - thickness, r.w, thickness});
        band({r.x, r.y + thickness, thickness, r.h - 2 * thickness});
        band({r.right() - thickness, r.y + thickness, thickness, r.h - 2 * thickness});
    }

    std::vector<std::string> wrap_title(const nkx::sdlpp::font& font, std::string_view title, int max_width) {
        std::vector<std::string> lines;
        std::string line;
        std::size_t i = 0;
        while (i < title.size()) {
            const std::size_t space = title.find(' ', i);
            const std::string_view word = title.substr(i, space == std::string_view::npos ? std::string_view::npos : space - i);
            const std::string candidate = line.empty() ? std::string(word) : line + " " + std::string(word);
            if (!line.empty() && width_of(font, candidate) > max_width) {
                lines.push_back(line + " ");
                line = std::string(word);
            } else {
                line = candidate;
            }
            i = space == std::string_view::npos ? title.size() : space + 1;
        }
        if (!line.empty() || lines.empty()) {
            lines.push_back(line);
        }
        return lines;
    }

    irect icon_title(const nkx::canvas& c, const theme& t, std::string_view title, int center_x, int top, int max_width,
                     bool wrap, bool selected, struct nk_color text_color) {
        const nkx::sdlpp::font& font = t.icon_font();
        const std::vector<std::string> lines = wrap ? wrap_title(font, title, max_width)
                                                    : std::vector<std::string>{std::string(title)};
        const int line_height = static_cast<int>(font.height());
        int widest = 0;
        for (const auto& l : lines) {
            widest = std::max(widest, width_of(font, l));
        }
        // The highlight: 2 pixels around the text horizontally, 1 above and below
        const irect box{center_x - (widest + 4) / 2, top, widest + 4, static_cast<int>(lines.size()) * line_height + 2};
        if (selected) {
            fill(c, box, t.color(res::sys_color::highlight));
        }
        const struct nk_color color = selected ? t.color(res::sys_color::highlight_text) : text_color;
        for (std::size_t i = 0; i < lines.size(); ++i) {
            const int w = width_of(font, lines[i]);
            c.text({.font = &font.native()},
                   nk_rect(static_cast<float>(center_x - w / 2), static_cast<float>(top + static_cast<int>(i) * line_height),
                           static_cast<float>(w + 1), static_cast<float>(line_height)),
                   color, lines[i]);
        }
        return box;
    }
}
