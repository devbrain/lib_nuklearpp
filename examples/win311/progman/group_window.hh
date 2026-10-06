#pragma once

/**
 * @file group_window.hh
 * @brief A Program Manager group: an MDI child showing its items as icons with titles
 */

#include "look/paint.hh"
#include "res/grp_file.hh"
#include "wm/scrollbar.hh"
#include "wm/window.hh"

#include <nuklearpp/backend/sdlpp.hh>

#include <string>
#include <vector>

namespace win311::progman {
    using look::irect;

    class group_window {
        public:
            struct item {
                std::string title;
                std::string command;
                nkx::sdlpp::texture icon;
                wm::ipoint position; ///< the item's place in the client area (its icon is 2 pixels in from it)
                std::string working_directory;
                std::string shortcut{"None"};  ///< as Program Item Properties shows it ("Ctrl + Alt + N")
                bool run_minimized{false};
                std::string icon_path;         ///< the file the icon came from, and its index there
                int icon_index{0};
            };

            /// The group read from a .GRP file; its icons become textures
            [[nodiscard]] static nkx::expected<group_window, std::string> from(const res::group& g,
                                                                               ::sdlpp::renderer& renderer);

            /// A new, empty group
            [[nodiscard]] static group_window empty(std::string name, wm::placement place);

            [[nodiscard]] const std::string& name() const noexcept { return m_name; }
            void rename(std::string name) { m_name = std::move(name); }
            /// The .GRP file it came from (empty for a new group)
            [[nodiscard]] const std::string& file() const noexcept { return m_file; }
            void set_file(std::string file) { m_file = std::move(file); }
            [[nodiscard]] wm::placement& place() noexcept { return m_place; }
            [[nodiscard]] const wm::placement& place() const noexcept { return m_place; }
            [[nodiscard]] const std::vector<item>& items() const noexcept { return m_items; }
            [[nodiscard]] std::vector<item>& items() noexcept { return m_items; }
            /// Adds an item at the first free place of the icon grid (IconSpacing by IconVerticalSpacing, as wide as
            /// the client area) and selects it
            void add_item(const look::theme& t, item it);
            /// The group's number in the Window menu (MDI numbers windows in the order they were created, from 1)
            [[nodiscard]] int number() const noexcept { return m_number; }
            void set_number(int n) noexcept { m_number = n; }
            [[nodiscard]] int selected() const noexcept { return m_selected; }
            void select(int index) noexcept { m_selected = index; }
            /// Removes item `index` (the selection moves to the next one, or the last)
            void remove_item(int index);

            /// Lays the client area out for this frame: which scroll bars it needs and their ranges (call before
            /// item_at, scroll and paint_client, with the client area in screen coordinates)
            void layout(const look::theme& t, irect client);

            /// The item whose icon or title is under `p` (screen coordinates), or -1
            [[nodiscard]] int item_at(const look::theme& t, struct nk_vec2 p) const;

            /// True if `p` is on a scroll bar (a press there starts scrolling)
            [[nodiscard]] bool on_scrollbar(struct nk_vec2 p) const;

            /// Feeds the mouse to the scroll bars; returns true while one of them holds it
            bool scroll(struct nk_vec2 mouse, bool pressed, bool down);

            /// Scrolls for the mouse wheel: `notches` up (positive) or down; the vertical bar, else the horizontal one
            /// (`horizontal` asks for the horizontal bar). Returns true if the view moved.
            bool wheel(float notches, bool horizontal);

            /// Paints the client area: background, items (the selected title highlighted when `active`), scroll bars
            void paint_client(const nkx::canvas& c, const look::theme& t, bool active) const;

        private:
            /// The icon's rectangle for an item, in screen coordinates
            [[nodiscard]] irect icon_rect(const item& it) const;
            /// An item's icon and title together, in client coordinates without scrolling
            [[nodiscard]] irect item_extent(const look::theme& t, const item& it) const;

            std::string m_name;
            std::string m_file;
            wm::placement m_place;
            std::vector<item> m_items;
            int m_selected{-1};
            int m_number{0};
            nkx::ui::scrollbar_state m_vertical{nkx::ui::scroll_axis::vertical};
            nkx::ui::scrollbar_state m_horizontal{nkx::ui::scroll_axis::horizontal};
            irect m_view;        ///< where the items show (the client area less the scroll bars), screen coordinates
            irect m_vbar;        ///< empty when not shown
            irect m_hbar;
            irect m_corner;      ///< between the two bars
    };

    /// The width icon titles wrap to
    [[nodiscard]] int title_width(const look::theme& t);
}
