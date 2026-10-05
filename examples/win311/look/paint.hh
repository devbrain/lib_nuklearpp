#pragma once

/**
 * @file paint.hh
 * @brief Windows 3.1's drawing primitives on nkx::canvas: pixel rectangles, the sizing frame, captions, the
 * display driver's bitmaps, the halftone drag outline and icon titles
 *
 * Every coordinate is a whole pixel of the 640x480 screen. These become the Windows 3.11 engine's painters.
 */

#include "look/theme.hh"

#include <nuklearpp/nuklearpp.hh>

#include <string>
#include <string_view>
#include <vector>

namespace win311::look {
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

    /// Windows 3.1's sizing frame, `thickness` pixels (BorderWidth + 1): an outer and an inner `line` with `border`
    /// between, and notches across it `corner` pixels from each corner (the corner sizing zones)
    void sizing_frame(const nkx::canvas& c, irect outer, int thickness, int corner, struct nk_color border,
                      struct nk_color line);

    /// A bitmap of the display driver at (x, y), at its size
    void bitmap(const nkx::canvas& c, const theme& t, obm which, int x, int y);

    /// The part `source` of a bitmap at (x, y); `inverted` draws it as InvertRect leaves it (theme::inverted)
    void bitmap_part(const nkx::canvas& c, const theme& t, obm which, irect source, int x, int y,
                     bool inverted = false);

    /// The check mark (OBM_CHECK) at (x, y) in `color`
    void check_mark(const nkx::canvas& c, const theme& t, int x, int y, struct nk_color color);

    /// Windows' DrawFocusRect: a dotted rectangle (every other pixel of its outline, screen-aligned) in `color`
    /// (what inverting the background gives: see inverse())
    void focus_rect(const nkx::canvas& c, irect r, struct nk_color color);

    /// `color` as inverting it on a 16-color display leaves it (palette index i becomes 15 - i)
    [[nodiscard]] struct nk_color inverse(struct nk_color color);

    /// Screen-aligned halftone dots in `color` over `r` (every other pixel): Windows' 50% gray brush
    void halftone(const nkx::canvas& c, const theme& t, irect r, struct nk_color color);

    /// One line of text with its top-left at (x, y); a `&` marks the next letter as a mnemonic (underlined), `&&`
    /// is a literal `&`
    void text(const nkx::canvas& c, const nkx::sdlpp::font& font, std::string_view text, int x, int y,
              struct nk_color color);

    /// The width of `text` drawn by look::text (mnemonic marks don't count)
    [[nodiscard]] int text_width(const nkx::sdlpp::font& font, std::string_view text);

    /// A font's average character width as USER computes it (the 52 letters' width / 52, rounded): the unit of
    /// dialog templates and menu bar spacing (8 for VGA's system font)
    [[nodiscard]] int average_char_width(const nkx::sdlpp::font& font);

    /// The halftone frame Windows drags: an outline `thickness` pixels wide of screen-aligned dots
    void halftone_frame(const nkx::canvas& c, const theme& t, irect r, int thickness);

    /// An icon's title under it: wrapped at word breaks to `max_width` (when `wrap`), each line centered on
    /// `center_x`, the text's top at `top`; `selected` draws it highlighted (from `top`, one line height plus 2 per
    /// line). Returns the title's rectangle (its highlight).
    irect icon_title(const nkx::canvas& c, const theme& t, std::string_view title, int center_x, int top, int max_width,
                     bool wrap, bool selected, struct nk_color text_color);

    /// The lines an icon title wraps to; a line broken at a space keeps it (Windows centers it with its width)
    [[nodiscard]] std::vector<std::string> wrap_title(const nkx::sdlpp::font& font, std::string_view title,
                                                      int max_width);
}
