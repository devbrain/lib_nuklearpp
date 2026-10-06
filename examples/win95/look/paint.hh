#pragma once

/**
 * @file paint.hh
 * @brief Windows 95's drawing primitives on nkx::canvas: pixel rectangles, the 3D edges, text and the focus
 * rectangle
 *
 * Every coordinate is a whole pixel of the screen. These become the Windows 95 engine's painters.
 */

#include "look/theme.hh"

#include <nuklearpp/nuklearpp.hh>

#include <string>
#include <string_view>

namespace win95::look {
    /// A rectangle of whole pixels; right() and bottom() are exclusive
    struct irect {
        int x{0};
        int y{0};
        int w{0};
        int h{0};

        [[nodiscard]] constexpr int right() const noexcept { return x + w; }
        [[nodiscard]] constexpr int bottom() const noexcept { return y + h; }
        [[nodiscard]] constexpr bool contains(int px, int py) const noexcept {
            return px >= x && py >= y && px < right() && py < bottom();
        }
        [[nodiscard]] constexpr bool contains(struct nk_vec2 p) const noexcept {
            return contains(static_cast<int>(p.x), static_cast<int>(p.y));
        }
        /// Shrunk by `n` on every side
        [[nodiscard]] constexpr irect inset(int n) const noexcept { return {x + n, y + n, w - 2 * n, h - 2 * n}; }
        [[nodiscard]] struct nk_rect nk() const noexcept {
            return nk_rect(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h));
        }
        [[nodiscard]] static irect of(struct nk_rect r) noexcept {
            return {static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.w), static_cast<int>(r.h)};
        }

        friend constexpr bool operator==(const irect&, const irect&) = default;
    };

    /// A solid rectangle
    void fill(const nkx::canvas& c, irect r, struct nk_color color);

    /// A 1-pixel frame: `top_left` along the top and left, `bottom_right` along the bottom and right (the corners
    /// at the top right and bottom left are bottom_right's)
    void frame(const nkx::canvas& c, irect r, struct nk_color top_left, struct nk_color bottom_right);

    /// The 3D edges Windows 95 draws, two pixels each
    enum class edge : std::uint8_t {
        button,         ///< a raised button: highlight, then 3D light; dark shadow, then shadow
        button_pressed, ///< a pressed one: dark shadow, then shadow; highlight, then 3D light
        window,         ///< windows, menus and the taskbar (EDGE_RAISED): 3D light, then highlight; dark shadow, then shadow
        sunken,         ///< fields (EDGE_SUNKEN): shadow, then dark shadow; highlight, then 3D light
    };
    void draw_edge(const nkx::canvas& c, const theme& t, irect r, edge e);

    /// One pixel sunken (BDR_SUNKENOUTER): the taskbar's notification area, status bar panes
    void thin_sunken(const nkx::canvas& c, const theme& t, irect r);

    /// One line of text with its top-left at (x, y); a `&` marks the next letter as a mnemonic (underlined)
    void text(const nkx::canvas& c, const nkx::sdlpp::font& font, std::string_view text, int x, int y,
              struct nk_color color);

    /// The width of `text` drawn by look::text (mnemonic marks don't count)
    [[nodiscard]] int text_width(const nkx::sdlpp::font& font, std::string_view text);

    /// A Marlett glyph of `size` (theme::marlett: 10, 12 or 13; others the largest that fits) centered in `inner`, as DrawFrameControl draws it: the em centered, the
    /// baseline at its bottom (Marlett's ascent is its em)
    void glyph(const nkx::canvas& c, const theme& t, int size, char g, irect inner, struct nk_color color);

    /// A glyph as Windows draws a disabled one: white a pixel down and right, then gray
    void embossed_glyph(const nkx::canvas& c, const theme& t, int size, char g, irect inner);

    /// A caption button (16 x 14 for an 18-pixel caption): raised, or pressed (the glyph a pixel down and right),
    /// its Marlett glyph ('r' close, '0' minimize, '1' maximize, '2' restore) grayed when disabled
    void caption_button(const nkx::canvas& c, const theme& t, irect r, char g, bool pressed, bool disabled = false);

    /// Text cut to `width` with "..." when it doesn't fit (as captions and task buttons cut theirs)
    [[nodiscard]] std::string ellipsized(const nkx::sdlpp::font& font, std::string_view text, int width);

    /// Windows' DrawFocusRect: a dotted outline, every other pixel (screen-aligned), in `color`
    void focus_rect(const nkx::canvas& c, irect r, struct nk_color color);

    /// `color` inverted, as an XOR with white leaves it (DrawFocusRect over a single color)
    [[nodiscard]] constexpr struct nk_color inverse_of(struct nk_color color) noexcept {
        return {static_cast<nk_byte>(255 - color.r), static_cast<nk_byte>(255 - color.g),
                static_cast<nk_byte>(255 - color.b), 255};
    }
}
