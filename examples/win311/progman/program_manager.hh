#pragma once

/**
 * @file program_manager.hh
 * @brief Program Manager: its window (frame, caption, menu bar) and the group windows in its client area (MDI),
 * with Windows 3.1's mouse behavior
 */

#include "look/cursors.hh"
#include "progman/group_window.hh"
#include "wm/menu.hh"
#include "res/installation.hh"
#include "res/ne_module.hh"

#include <nuklearpp/nuklearpp.hh>

#include <memory>
#include <string>
#include <vector>

namespace win311::progman {
    class program_manager {
        public:
            [[nodiscard]] static nkx::expected<std::unique_ptr<program_manager>, std::string>
            create(const res::installation& inst, const look::theme& t, ::sdlpp::renderer& renderer);

            /// Reads the mouse and acts on it (call once a frame, before painting)
            void update(nkx::context_ref ctx);

            /// The Nuklear window Program Manager draws in (its outer rectangle), or empty when it is minimized
            [[nodiscard]] irect window_rect() const;

            /// Paints Program Manager in its window (inside nkx_window at window_rect())
            void paint(nkx::context_ref ctx) const;

            /// Paints what Program Manager puts on the desktop: its icon when minimized
            void paint_desktop(nkx::context_ref ctx) const;

            /// The open menu's popup on the screen (its Nuklear window, above every other), or empty
            [[nodiscard]] irect popup_rect() const;

            /// Paints the open menu's popup (inside nkx_window at popup_rect())
            void paint_popup(nkx::context_ref ctx) const;

            /// The cursor for the mouse at `mouse`: a sizing arrow over a sizing border or while sizing, else the arrow
            [[nodiscard]] look::cursor_shape cursor_at(struct nk_vec2 mouse) const;

            // Window menu commands
            void cascade();
            void tile();
            void arrange_icons();

            /// Carries out a menu command: a system command (SC_*) for `owner` (-1: Program Manager, else a group's
            /// index), or one of Program Manager's menu items
            void command(std::uint16_t id, int owner);

        private:
            /// Which titles an open menu switches between while the mouse is held: Program Manager's (its system
            /// menu box, a maximized group's box, the menu bar), a group window's system menu box, or an icon
            enum class menu_session : std::uint8_t { window, child, icon };

            /// The titles of `session` for `owner`, their items enabled and checked for the current state
            [[nodiscard]] std::vector<wm::menu_title> menu_titles(menu_session session, int owner) const;
            /// Opens the menu of `session`'s title owned by `owner` (`bar_index`: a menu bar title, -1: a system
            /// menu); `held`: the button is down (a press), else it stays open (a click on an icon)
            void open_menu(menu_session session, int owner, int bar_index, bool held, struct nk_vec2 mouse);
            /// The menu bar titles' rectangles
            [[nodiscard]] std::vector<irect> bar_titles() const;
            [[nodiscard]] std::vector<res::menu_item> system_menu(int owner) const;
            [[nodiscard]] std::vector<res::menu_item> bar_menu(std::size_t index) const;
            [[nodiscard]] irect desktop_icon() const;
            /// The group with Window menu number `number`, or -1
            [[nodiscard]] int group_by_number(int number) const;
            void next_child();
            [[nodiscard]] wm::frame_layout layout() const;
            [[nodiscard]] irect client() const;
            [[nodiscard]] irect outer() const;
            [[nodiscard]] wm::frame_layout child_layout(const group_window& g) const;
            [[nodiscard]] irect child_icon(const group_window& g) const;
            /// A maximized group's restore button, at the menu bar's right end
            [[nodiscard]] irect menu_restore_button() const;
            [[nodiscard]] int maximized_child() const;
            [[nodiscard]] int top_child_at(struct nk_vec2 p) const;
            void activate(int index);
            void handle_mouse(nkx::context_ref ctx);
            void wheel(struct nk_vec2 mouse, struct nk_vec2 delta, bool shift);
            void press(nkx::context_ref ctx, struct nk_vec2 mouse, bool double_click);
            void finish_drag(struct nk_vec2 mouse);
            void place_icon(group_window& g);
            /// Lays every group's client area out (scroll bars) for its current place
            void layout_groups();
            void minimize_child(int index);
            void maximize_child(int index);
            void restore_child(int index);

            const look::theme* m_theme{nullptr};
            wm::metrics m_metrics;
            wm::frame_style m_style{.sizable = true, .minimize_box = true, .maximize_box = true, .menu_bar = true};
            wm::frame_style m_child_style{.sizable = true, .minimize_box = true, .maximize_box = true,
                                          .mdi_child = true};
            wm::placement m_place;              ///< on the screen
            std::vector<res::menu_item> m_menu;
            std::vector<res::menu_item> m_system_menu;       ///< USER.EXE's #1: top-level windows
            std::vector<res::menu_item> m_child_system_menu; ///< USER.EXE's #2: MDI children
            wm::menu_metrics m_menu_metrics;
            wm::menu_tracker m_menus;
            menu_session m_session{menu_session::window};
            int m_session_owner{-1};
            std::vector<wm::menu_title> m_titles;   ///< the open session's, this frame
            bool m_auto_arrange{false};
            bool m_minimize_on_use{false};
            bool m_save_settings{true};
            bool m_desktop_icon_pressed{false};     ///< a press on Program Manager's icon, waiting for its release
            std::vector<group_window> m_groups; ///< back to front; the last one is active
            nkx::sdlpp::texture m_group_icon;
            nkx::sdlpp::texture m_app_icon;
            wm::drag m_drag;
            bool m_drag_is_child{false};
    };
}
