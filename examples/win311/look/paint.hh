#pragma once

/**
 * @file paint.hh
 * @brief Windows 3.1's drawing primitives on nkx::canvas: pixel rectangles, the sizing frame, captions, the
 * display driver's bitmaps, the halftone drag outline and icon titles
 *
 * Every coordinate is a whole pixel of the 640x480 screen. The primitives both Windows looks draw alike are
 * wincommon::look's, brought in here.
 */

#include "look/theme.hh"

#include "wincommon/look/paint.hh"

#include <nuklearpp/nuklearpp.hh>

#include <string>
#include <string_view>
#include <vector>

namespace win311::look {
    // The primitives both Windows looks share
    using wincommon::look::average_char_width;
    using wincommon::look::fill;
    using wincommon::look::irect;
    using wincommon::look::outline;
    using wincommon::look::text;
    using wincommon::look::text_width;
    using wincommon::look::wrap_title;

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

    /// Windows 3.1's DrawFocusRect: a dotted rectangle, its top and bottom rows short of the corners (measured), in
    /// `color` (what inverting the background gives: see inverse())
    inline void focus_rect(const nkx::canvas& c, irect r, struct nk_color color) {
        wincommon::look::focus_rect(c, r, color, false);
    }

    /// `color` as inverting it on a 16-color display leaves it (palette index i becomes 15 - i)
    [[nodiscard]] struct nk_color inverse(struct nk_color color);

    /// Screen-aligned halftone dots in `color` over `r` (every other pixel): Windows' 50% gray brush
    inline void halftone(const nkx::canvas& c, const theme& t, irect r, struct nk_color color) {
        wincommon::look::halftone(c, t.halftone_pattern(), r, color);
    }

    /// The halftone frame Windows drags: an outline `thickness` pixels wide of screen-aligned dots
    inline void halftone_frame(const nkx::canvas& c, const theme& t, irect r, int thickness) {
        wincommon::look::halftone_frame(c, t.halftone_pattern(), r, thickness);
    }

    /// An icon's title under it: wrapped at word breaks to `max_width` (when `wrap`), each line centered on
    /// `center_x`, the text's top at `top`; `selected` draws it highlighted (from `top`, one line height plus 2 per
    /// line). Returns the title's rectangle (its highlight).
    irect icon_title(const nkx::canvas& c, const theme& t, std::string_view title, int center_x, int top, int max_width,
                     bool wrap, bool selected, struct nk_color text_color);
}
