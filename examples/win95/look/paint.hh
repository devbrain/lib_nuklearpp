#pragma once

/**
 * @file paint.hh
 * @brief Windows 95's drawing primitives on nkx::canvas: pixel rectangles, the 3D edges, text and the focus
 * rectangle
 *
 * Every coordinate is a whole pixel of the screen. The primitives both Windows looks draw alike are
 * wincommon::look's, brought in here.
 */

#include "look/theme.hh"

#include "wincommon/look/paint.hh"

#include <nuklearpp/nuklearpp.hh>

#include <string>
#include <string_view>

namespace win95::look {
    // The primitives both Windows looks share
    using wincommon::look::ellipsized;
    using wincommon::look::fill;
    using wincommon::look::frame;
    using wincommon::look::inverse_of;
    using wincommon::look::irect;
    using wincommon::look::text;
    using wincommon::look::text_width;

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

    /// A Marlett glyph of `size` (theme::marlett: 10, 12 or 13; others the largest that fits) centered in `inner`, as DrawFrameControl draws it: the em centered, the
    /// baseline at its bottom (Marlett's ascent is its em)
    void glyph(const nkx::canvas& c, const theme& t, int size, char g, irect inner, struct nk_color color);

    /// A glyph as Windows draws a disabled one: white a pixel down and right, then gray
    void embossed_glyph(const nkx::canvas& c, const theme& t, int size, char g, irect inner);

    /// A caption button (16 x 14 for an 18-pixel caption): raised, or pressed (the glyph a pixel down and right),
    /// its Marlett glyph ('r' close, '0' minimize, '1' maximize, '2' restore) grayed when disabled
    void caption_button(const nkx::canvas& c, const theme& t, irect r, char g, bool pressed, bool disabled = false);

    /// Windows 95's DrawFocusRect: a dotted outline, every other pixel (screen-aligned), in `color`
    inline void focus_rect(const nkx::canvas& c, irect r, struct nk_color color) {
        wincommon::look::focus_rect(c, r, color, true);
    }
}
