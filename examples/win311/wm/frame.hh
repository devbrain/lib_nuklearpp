#pragma once

/**
 * @file frame.hh
 * @brief A Windows 3.1 framed window's geometry: where the frame, caption, its buttons, the menu bar and the
 * client area go, which part a point is over, and painting it
 *
 * Measured from Windows 3.1 at VGA resolution with BorderWidth=3: the frame is BorderWidth + 1 pixels (outer line,
 * border, inner line); the caption bar is 18 pixels with a line under it; the system menu box is 18 pixels wide
 * with a line after it; the minimize and maximize buttons are 19 pixels wide (their bitmaps carry their left
 * line); the menu bar is 18 pixels with a line under it; the frame's corner zones reach the system menu box's
 * edge (frame + 18 pixels).
 */

#include "look/paint.hh"

#include <string_view>

namespace win311::wm {
    using look::irect;

    /// The parts of a framed window, as Windows' hit tests name them
    enum class part : std::uint8_t {
        none, client, caption, sysmenu, minimize, maximize, menu_bar,
        frame, ///< a fixed (not sizing) frame: inert
        left, right, top, bottom, top_left, top_right, bottom_left, bottom_right,
    };

    [[nodiscard]] constexpr bool is_border(part p) noexcept { return p >= part::left; }

    struct frame_style {
        bool sizable{true};
        bool minimize_box{true};
        bool maximize_box{true};
        bool menu_bar{false};
        bool mdi_child{false}; ///< the small system menu box
    };

    struct metrics {
        int frame{4};    ///< sizing frame thickness
        int bar{18};     ///< caption and menu bar height (without the line under them)
        int box{18};     ///< system menu box width
        int button{19};  ///< minimize / maximize button width

        [[nodiscard]] int corner() const noexcept { return frame + box; }
        [[nodiscard]] static metrics from(int border_width) noexcept { return metrics{border_width + 1}; }
    };

    struct frame_layout {
        irect outer;
        irect caption;   ///< the caption bar (without its line)
        irect sysmenu;
        irect title;     ///< where the title is centered
        irect minimize;  ///< empty without a minimize box
        irect maximize;  ///< empty without a maximize box
        irect menu_bar;  ///< empty without a menu
        irect client;
    };

    [[nodiscard]] frame_layout layout_frame(irect outer, const frame_style& style, const metrics& m);

    /// The part of the window under (x, y); part::none outside it
    [[nodiscard]] part hit_test(const frame_layout& l, const frame_style& style, const metrics& m, struct nk_vec2 p);

    /// The window's outer rectangle for a client rectangle (the inverse of layout_frame)
    [[nodiscard]] irect outer_for_client(irect client, const frame_style& style, const metrics& m);

    struct frame_paint {
        std::string_view title;
        bool active{false};
        bool maximized{false};   ///< the maximize box shows the restore bitmap
        part pressed{part::none}; ///< a caption button drawn pressed (sysmenu: its menu is open, the box inverted)
    };

    /// Paints the frame, the caption with its system menu box, buttons and title, and the menu bar's background
    /// and line; not the client area
    void paint_frame(const nkx::canvas& c, const look::theme& t, const frame_layout& l, const frame_style& style,
                     const metrics& m, const frame_paint& p);

    /**
     * @brief A dialog's frame (DS_MODALFRAME with a caption and a system menu box), measured from Windows 3.1 at
     * VGA: a black outline, a band in the caption's color (4 pixels; 3 at the top), a white line round the caption,
     * the 18-pixel caption with the window's system menu box and a line under it, then the client area.
     */
    struct dialog_layout {
        irect outer;
        irect client;
        irect caption;   ///< the bar, the system menu box included
        irect sysmenu;
        irect title;     ///< after the system menu box's line
    };

    [[nodiscard]] dialog_layout layout_dialog(irect client);

    /// The client area for a dialog whose frame's top-left is `outer_x`, `outer_y`
    [[nodiscard]] inline irect dialog_client_at(int outer_x, int outer_y, int w, int h) {
        return {outer_x + 5, outer_y + 24, w, h};
    }

    void paint_dialog_frame(const nkx::canvas& c, const look::theme& t, const dialog_layout& l, std::string_view title,
                            bool active, bool sysmenu_open);
}
