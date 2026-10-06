#pragma once

/**
 * @file paint.hh
 * @brief The drawing primitives the Windows looks share, on nkx::canvas: pixel rectangles, fills and frames, text
 * with mnemonic marks as GDI draws it, the dotted focus rectangle, halftone dots, cut and wrapped titles
 * (docs/design/engines.md §3.3)
 *
 * Every coordinate is a whole pixel of the screen. What a look measured for itself (its edges, glyphs, bitmaps)
 * stays in the look.
 */

#include <nuklearpp/backend/sdlpp.hh>
#include <nuklearpp/nuklearpp.hh>

#include <string>
#include <string_view>
#include <vector>

namespace wincommon::look {
    /// A rectangle of whole pixels; right() and bottom() are exclusive
    struct irect {
        int x{0};
        int y{0};
        int w{0};
        int h{0};

        [[nodiscard]] constexpr int right() const noexcept { return x + w; }
        [[nodiscard]] constexpr int bottom() const noexcept { return y + h; }
        [[nodiscard]] constexpr bool empty() const noexcept { return w <= 0 || h <= 0; }
        [[nodiscard]] constexpr bool contains(int px, int py) const noexcept {
            return px >= x && py >= y && px < right() && py < bottom();
        }
        [[nodiscard]] constexpr bool contains(struct nk_vec2 p) const noexcept {
            return contains(static_cast<int>(p.x), static_cast<int>(p.y));
        }
        /// Shrunk by `n` on every side
        [[nodiscard]] constexpr irect inset(int n) const noexcept { return {x + n, y + n, w - 2 * n, h - 2 * n}; }
        [[nodiscard]] constexpr irect moved(int dx, int dy) const noexcept { return {x + dx, y + dy, w, h}; }
        [[nodiscard]] struct nk_rect nk() const noexcept {
            return nk_rect(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h));
        }
        /// A Nuklear rectangle's whole pixels (truncated)
        [[nodiscard]] static irect of(struct nk_rect r) noexcept {
            return {static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.w), static_cast<int>(r.h)};
        }
        [[nodiscard]] static constexpr irect intersection(const irect& a, const irect& b) noexcept {
            const int l = a.x > b.x ? a.x : b.x;
            const int t = a.y > b.y ? a.y : b.y;
            const int r = a.right() < b.right() ? a.right() : b.right();
            const int btm = a.bottom() < b.bottom() ? a.bottom() : b.bottom();
            return {l, t, r - l, btm - t};
        }

        friend constexpr bool operator==(const irect&, const irect&) = default;
    };

    /// A solid rectangle
    void fill(const nkx::canvas& c, irect r, struct nk_color color);

    /// A 1-pixel rectangle outline
    void outline(const nkx::canvas& c, irect r, struct nk_color color);

    /// A 1-pixel frame: `top_left` along the top and left, `bottom_right` along the bottom and right (the corners
    /// at the top right and bottom left are bottom_right's)
    void frame(const nkx::canvas& c, irect r, struct nk_color top_left, struct nk_color bottom_right);

    /// Windows' DrawFocusRect: a dotted outline, every other pixel (screen-aligned), in `color` (what inverting the
    /// background gives). `corners`: the top and bottom rows reach the corners (Windows 95's; Windows 3.1's don't)
    void focus_rect(const nkx::canvas& c, irect r, struct nk_color color, bool corners);

    /// `color` inverted, as an XOR with white leaves it (DrawFocusRect over a single color on a true-color screen)
    [[nodiscard]] constexpr struct nk_color inverse_of(struct nk_color color) noexcept {
        return {static_cast<nk_byte>(255 - color.r), static_cast<nk_byte>(255 - color.g),
                static_cast<nk_byte>(255 - color.b), 255};
    }

    /// A string's width in whole pixels (rounded), as GDI measures it; `&` marks count as text
    [[nodiscard]] int raw_text_width(const nkx::sdlpp::font& font, std::string_view text);

    /// One line of text with its top-left at (x, y); a `&` marks the next letter as a mnemonic, underlined as GDI
    /// does (the row under the baseline, the letter's cell wide, a pixel more emboldened); `&&` is a literal `&`
    void text(const nkx::canvas& c, const nkx::sdlpp::font& font, std::string_view text, int x, int y,
              struct nk_color color);

    /// The width of `text` drawn by look::text (mnemonic marks don't count)
    [[nodiscard]] int text_width(const nkx::sdlpp::font& font, std::string_view text);

    /// A font's average character width as USER computes it (the 52 letters' width / 52, rounded): the unit of
    /// dialog templates (with the font's height: its base units)
    [[nodiscard]] int average_char_width(const nkx::sdlpp::font& font);

    /// Screen-aligned halftone dots in `color` over `r` (every other pixel): Windows' 50% gray brush. `pattern`: a
    /// screen-size texture of white dots (the rest clear), drawn where `r` is on it
    void halftone(const nkx::canvas& c, const nkx::sdlpp::texture& pattern, irect r, struct nk_color color);

    /// The halftone frame Windows drags: an outline `thickness` pixels wide of black screen-aligned dots
    void halftone_frame(const nkx::canvas& c, const nkx::sdlpp::texture& pattern, irect r, int thickness);

    /// Text cut to `width` with "..." when it doesn't fit (as captions and task buttons cut theirs)
    [[nodiscard]] std::string ellipsized(const nkx::sdlpp::font& font, std::string_view text, int width);

    /// The lines an icon title wraps to at its spaces, each at most `max_width` (a word wider stays whole); a line
    /// broken at a space keeps it (Windows centers it with its width)
    [[nodiscard]] std::vector<std::string> wrap_title(const nkx::sdlpp::font& font, std::string_view title,
                                                      int max_width);
}
