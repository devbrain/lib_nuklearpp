#pragma once

/**
 * @file menu.hh
 * @brief Windows 3.1's menus: a popup's layout and painting, and the mouse tracking that opens, switches and
 * chooses (docs/design/win311_progman.md §11)
 *
 * Measured from Windows 3.1 at VGA resolution: a popup has a 1-pixel border; items are as tall as the menu bar
 * (18), separators 7 with their line on the 4th row; labels start one check mark (14) and a pixel in, shortcut
 * text (after a tab) is left-aligned one average character (8) after the widest label, and one check mark's width
 * ends the item.
 */

#include "wm/window.hh"
#include "res/ne_module.hh"

#include <cstdint>
#include <functional>
#include <string_view>
#include <vector>

namespace win311::wm {
    using look::irect;

    /// What a popup's layout needs to know of the font and bitmaps
    struct menu_metrics {
        std::function<int(std::string_view)> text_width; ///< a label's width (mnemonic marks don't count)
        int average_char{8};  ///< the font's average character width
        int check{14};        ///< OBM_CHECK's width
        int item_height{18};  ///< the menu bar's height without its line
        int separator_height{7};
    };

    /// A popup menu laid out on the screen
    struct popup_layout {
        irect outer;                ///< with its border
        std::vector<irect> items;   ///< each item's rectangle (the border's inner width), in the items' order
        int label_x{0};             ///< where labels start
        int shortcut_x{0};          ///< where shortcut texts start
    };

    /// The popup for `items` with its top-left at (x, y)
    [[nodiscard]] popup_layout layout_popup(const std::vector<res::menu_item>& items, const menu_metrics& m, int x,
                                            int y);

    /// Places a popup of `size` at `below` (its top-left), moved left to stay on the screen, or above `above_y` (its
    /// bottom there) when it doesn't fit below
    [[nodiscard]] ipoint place_popup(ipoint size, ipoint below, int above_y, ipoint screen);

    /// Paints a popup; `highlighted` is the item under the mouse (-1: none)
    void paint_popup(const nkx::canvas& c, const look::theme& t, const std::vector<res::menu_item>& items,
                     const popup_layout& layout, int highlighted);

    /// The label and the shortcut text of an item ("&Close\tAlt+F4")
    struct item_text {
        std::string_view label;
        std::string_view shortcut;
    };
    [[nodiscard]] item_text split_item_text(std::string_view text);

    /// One title a menu opens from: a menu bar title, a system menu box or a minimized window's icon
    struct menu_title {
        irect hot;                               ///< where the mouse opens it
        std::vector<res::menu_item> items;       ///< its popup's items (enabled and checked as they are now)
        ipoint below;                      ///< the popup's top-left when it fits there
        int above_y{0};                          ///< else the popup's bottom
        int owner{-1};                           ///< whose (the caller's index; for system menus)
        bool system{false};                      ///< a system menu box or an icon (a double click acts on it)
    };

    /**
     * Windows' menu mouse tracking. A press on a title opens its menu; while the button is held, moving onto
     * another title switches to it, and the release chooses the item under it (over the title it stays open,
     * elsewhere it closes). An open menu follows the mouse along the titles and highlights items; a press on an
     * item chooses on its release, on its own title closes it, elsewhere closes it (the press goes nowhere else).
     * Grayed items and separators highlight but aren't chosen.
     */
    class menu_tracker {
        public:
            struct result {
                std::uint16_t command{0}; ///< the chosen item's ID, 0 if none
                int owner{-1};            ///< the chosen menu's title's owner
            };

            [[nodiscard]] bool active() const noexcept { return m_open >= 0; }
            [[nodiscard]] int open_title() const noexcept { return m_open; }
            [[nodiscard]] int highlighted() const noexcept { return m_item; }
            /// The open popup's layout (valid while active, after update)
            [[nodiscard]] const popup_layout& layout() const noexcept { return m_layout; }

            /// Opens title `index` (a press on it: the button is held)
            void open(int index, bool held = true);
            void close() noexcept;

            /// Follows the mouse for this frame; the titles are the ones open() was given an index into
            result update(const std::vector<menu_title>& titles, const menu_metrics& m, ipoint screen,
                          struct nk_vec2 mouse, bool pressed, bool down);

        private:
            [[nodiscard]] int title_at(const std::vector<menu_title>& titles, struct nk_vec2 p) const;
            [[nodiscard]] int item_at(struct nk_vec2 p) const;
            void relayout(const std::vector<menu_title>& titles, const menu_metrics& m, ipoint screen);

            int m_open{-1};
            int m_item{-1};
            bool m_held{false};
            popup_layout m_layout;
    };
}
