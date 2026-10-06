/**
 * @file paint.cc
 * @brief The drawing primitives the Windows looks share
 */

#include "wincommon/look/paint.hh"

namespace wincommon::look {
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

        /// The length of the UTF-8 sequence that starts with `lead` (a marked letter may be any character)
        [[nodiscard]] std::size_t utf8_length(char lead) noexcept {
            const auto b = static_cast<unsigned char>(lead);
            return b < 0xC0 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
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

    void frame(const nkx::canvas& c, irect r, struct nk_color top_left, struct nk_color bottom_right) {
        fill(c, {r.x, r.y, r.w - 1, 1}, top_left);
        fill(c, {r.x, r.y + 1, 1, r.h - 2}, top_left);
        fill(c, {r.right() - 1, r.y, 1, r.h}, bottom_right);
        fill(c, {r.x, r.bottom() - 1, r.w - 1, 1}, bottom_right);
    }

    void focus_rect(const nkx::canvas& c, irect r, struct nk_color color, bool corners) {
        if (r.empty()) {
            return;
        }
        const auto dot = [&](int x, int y) {
            if (((x + y) & 1) == 0) {
                c.fill_rect(nk_rect(static_cast<float>(x), static_cast<float>(y), 1, 1), color);
            }
        };
        const int skip = corners ? 0 : 1;
        for (int x = r.x + skip; x < r.right() - skip; ++x) {
            dot(x, r.y);
            dot(x, r.bottom() - 1);
        }
        for (int y = r.y + 1; y < r.bottom() - 1; ++y) {
            dot(r.x, y);
            dot(r.right() - 1, y);
        }
    }

    int raw_text_width(const nkx::sdlpp::font& font, std::string_view text) {
        const struct nk_user_font& f = font.native();
        return static_cast<int>(f.width(f.userdata, f.height, text.data(), static_cast<int>(text.size())) + 0.5f);
    }

    void text(const nkx::canvas& c, const nkx::sdlpp::font& font, std::string_view s, int x, int y,
              struct nk_color color) {
        const plain_text plain = strip_mnemonic(s);
        if (plain.text.empty()) {
            return;
        }
        const int w = raw_text_width(font, plain.text);
        const int h = static_cast<int>(font.height());
        c.text({.font = &font.native()}, nk_rect(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w + 1),
                                                 static_cast<float>(h)),
               color, plain.text);
        if (plain.underline != std::string::npos) {
            const std::string_view rest = std::string_view(plain.text);
            const int ux = x + raw_text_width(font, rest.substr(0, plain.underline));
            // GDI's underline: a row under the baseline (ascent + 1), as wide as the letter's cell (emboldened, a
            // pixel more: the overhang)
            const int uw = raw_text_width(font, rest.substr(plain.underline, utf8_length(rest[plain.underline]))) +
                           (font.is_synthetic_bold() ? 1 : 0);
            fill(c, {ux, y + static_cast<int>(font.ascent()) + 1, uw, 1}, color);
        }
    }

    int text_width(const nkx::sdlpp::font& font, std::string_view s) {
        return raw_text_width(font, strip_mnemonic(s).text);
    }

    int average_char_width(const nkx::sdlpp::font& font) {
        return (raw_text_width(font, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") + 26) / 52;
    }

    void halftone(const nkx::canvas& c, const nkx::sdlpp::texture& pattern, irect r, struct nk_color color) {
        const irect clipped = irect::intersection(r, {0, 0, pattern.width(), pattern.height()});
        if (!clipped.empty()) {
            c.image(clipped.nk(), pattern.sub_image(clipped.nk()), color);
        }
    }

    void halftone_frame(const nkx::canvas& c, const nkx::sdlpp::texture& pattern, irect r, int thickness) {
        const auto band = [&](irect b) { halftone(c, pattern, b, nk_rgb(0, 0, 0)); };
        band({r.x, r.y, r.w, thickness});
        band({r.x, r.bottom() - thickness, r.w, thickness});
        band({r.x, r.y + thickness, thickness, r.h - 2 * thickness});
        band({r.right() - thickness, r.y + thickness, thickness, r.h - 2 * thickness});
    }

    std::string ellipsized(const nkx::sdlpp::font& font, std::string_view text, int width) {
        if (text_width(font, text) <= width) {
            return std::string(text);
        }
        std::string cut(text);
        while (!cut.empty()) {
            // Drop a whole UTF-8 character
            std::size_t n = cut.size() - 1;
            while (n > 0 && (static_cast<unsigned char>(cut[n]) & 0xC0) == 0x80) {
                --n;
            }
            cut.resize(n);
            if (text_width(font, cut + "...") <= width) {
                break;
            }
        }
        return cut + "...";
    }

    std::vector<std::string> wrap_title(const nkx::sdlpp::font& font, std::string_view title, int max_width) {
        std::vector<std::string> lines;
        std::string line;
        std::size_t i = 0;
        while (i < title.size()) {
            const std::size_t space = title.find(' ', i);
            const std::string_view word =
                title.substr(i, space == std::string_view::npos ? std::string_view::npos : space - i);
            const std::string candidate = line.empty() ? std::string(word) : line + " " + std::string(word);
            if (!line.empty() && raw_text_width(font, candidate) > max_width) {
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
}
