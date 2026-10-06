#pragma once

/**
 * @file program_manager.hh
 * @brief Program Manager: its window (a toolkit framed window: the toolkit runs its frame, wm::window_look paints
 * it), its menu bar, and the group windows in its client area (MDI), with Windows 3.1's mouse behavior
 */

#include "look/cursors.hh"
#include "look/control_look.hh"
#include "look/menu_look.hh"
#include "look/widget_look.hh"
#include "wm/desktop.hh"
#include "wm/window_look.hh"
#include "ui/dialog_box.hh"
#include "ui/file_open.hh"
#include "ui/message_box.hh"
#include "ui/shell_about.hh"
#include "progman/group_window.hh"
#include "res/installation.hh"
#include "res/ne_module.hh"

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/ui/context.hh>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace win311::progman {
    class program_manager {
        public:
            /// Its Nuklear window, and the desktop's (where its icon is when minimized)
            static constexpr const char* window_name = "Program Manager";
            static constexpr const char* desktop_name = wm::desktop::window_name;

            [[nodiscard]] static nkx::expected<std::unique_ptr<program_manager>, std::string>
            create(const res::installation& inst, const look::theme& t, ::sdlpp::renderer& renderer);

            /// Reads the mouse and acts on it (once a frame, in the toolkit's frame, before painting)
            void update(nkx::ui::context& ui);

            /// Declares the menus (the toolkit draws and tracks them) and carries out the chosen commands. At the
            /// frame's top level, after the windows: a minimized Program Manager's icon menu; `in_window` (in its
            /// framed window, after its client area is painted): the system menu boxes and the menu bar
            void declare_menus(nkx::ui::context& ui, bool in_window = false);

            /// Windows 3.1's look for the toolkit's menus
            [[nodiscard]] const look::menu_look& menu_painter() const noexcept { return *m_menu_look; }
            /// Windows 3.1's frames for the toolkit's framed windows (dialogs, applications)
            [[nodiscard]] const wm::window_look& window_painter() const noexcept { return *m_window_look; }
            /// Windows 3.1's look for the toolkit's dialog controls
            [[nodiscard]] const look::control_look& control_painter() const noexcept { return *m_control_look; }
            /// Its icon views' painter (the groups'), and the scroll bars'
            [[nodiscard]] const look::widget_look& widget_painter() const noexcept { return *m_widget_look; }
            [[nodiscard]] const wm::scrollbar_look& scrollbar_painter() const noexcept { return *m_scrollbar_look; }

            /// Builds the open dialogs and acts on their buttons: at the frame's top level, after the menus
            void dialogs(nkx::ui::context& ui);
            /// Starts programs the playground has (a program's command line: true if it started one)
            void set_launcher(std::function<bool(const std::string&)> launcher) { m_launcher = std::move(launcher); }

            /// Exit Windows was confirmed: the program should end
            [[nodiscard]] bool quit_requested() const noexcept { return m_quit; }


            /// Builds its window: a toolkit framed window (wm::window_look paints the frame), its content painted by
            /// paint(). At the frame's top level, after the desktop.
            void build_window(nkx::ui::context& ui);

            /// Paints Program Manager's menu bar and client area (build_window does, in its framed window)
            void paint(nkx::context_ref ctx) const;

            /// Its icon on the desktop while it is minimized (each frame, before the desktop's update)
            void add_icon(wm::desktop& d) const;
            /// What the mouse did to its icon (after the desktop's update): restore, or its system menu
            void icon_events(const wm::desktop& d);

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
            /// The toolkit's titles of system menu boxes and icons (`owner`: -1 Program Manager, else a group's index)
            [[nodiscard]] std::string box_title(int owner) const;
            [[nodiscard]] std::string icon_title(int owner) const;
            [[nodiscard]] std::vector<res::menu_item> system_menu(int owner) const;
            [[nodiscard]] std::vector<res::menu_item> bar_menu(std::size_t index) const;
            /// The group with Window menu number `number`, or -1
            [[nodiscard]] int group_by_number(int number) const;
            void next_child();
            /// Starts item `item` of group `index`: the stub message (the playground runs no programs)
            void launch(int index, int item);
            /// File > Delete: the selected item, or the active group when it is an icon (after confirming)
            void confirm_delete();
            void show_message(const std::string& caption, const std::string& text, std::uint16_t icon, ui::mb_buttons b);
            // File > New, Open, Properties, Run, and their dialogs
            [[nodiscard]] bool any_dialog_open() const;
            /// Where dialogs are placed from: the client area's top-left
            [[nodiscard]] wm::ipoint owner_origin() const;
            /// The icon for a program: its first, else Program Manager's default; where it came from in `path`/`index`
            [[nodiscard]] nkx::sdlpp::texture icon_for(const std::string& command, std::string& path, int& index) const;
            void new_object();
            void open_selected();
            void properties();
            void edit_item(int group, int item, const std::string& title, const std::string& command,
                           const std::string& directory, const std::string& shortcut, bool minimized,
                           const nkx::sdlpp::texture* icon);
            void program_dialogs(nkx::ui::context& ui);
            void apply_item();
            void apply_group();
            /// File > Move (F7), Copy (F8): the selected item to the group chosen
            void move_or_copy(bool copy);
            void apply_move();
            [[nodiscard]] std::vector<std::string> sorted_group_names() const;
            /// Change Icon (from Program Item Properties)
            [[nodiscard]] std::vector<nkx::sdlpp::texture> icons_of(const std::string& path) const;
            void load_icon_choices(const std::string& file);
            void open_change_icon();
            void apply_change_icon();
            /// Browse... (COMMDLG's File Open over the installation), for a dialog's field
            enum class browse_for : std::uint8_t { item_command, run_command, icon_file };
            void browse(browse_for what);
            [[nodiscard]] const nkx::sdlpp::texture* system_icon(std::uint16_t id) const;
            [[nodiscard]] wm::frame_layout layout() const;
            /// "Program Manager", with a maximized group's name
            [[nodiscard]] std::string title() const;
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
            nkx::ui::window_state m_window;     ///< m_place, as the toolkit's framed window has it
            std::vector<res::menu_item> m_menu;
            std::vector<res::menu_item> m_system_menu;       ///< USER.EXE's #1: top-level windows
            std::vector<res::menu_item> m_child_system_menu; ///< USER.EXE's #2: MDI children
            std::unique_ptr<look::menu_look> m_menu_look;
            std::unique_ptr<look::control_look> m_control_look;
            std::unique_ptr<wm::window_look> m_window_look;
            std::unique_ptr<look::widget_look> m_widget_look;
            std::unique_ptr<wm::scrollbar_look> m_scrollbar_look;
            std::optional<ui::dialog_box> m_about;     ///< SHELL.DLL's About box
            std::optional<ui::dialog_box> m_exit;      ///< Exit Windows
            std::map<std::uint16_t, nkx::sdlpp::texture> m_system_icons; ///< the display driver's (OIC_*)
            bool m_quit{false};
            std::function<bool(const std::string&)> m_launcher;
            /// The open message box, and what its Yes does
            std::optional<ui::dialog_box> m_message;
            enum class pending : std::uint8_t { none, delete_item, delete_group };
            pending m_pending{pending::none};
            int m_pending_group{0};  ///< the group's number
            int m_pending_item{-1};
            std::optional<res::ne_module> m_exe;  ///< PROGMAN.EXE (its strings)
            const res::installation* m_inst{nullptr};
            ::sdlpp::renderer* m_renderer{nullptr};
            std::optional<ui::dialog_box> m_new;          ///< New Program Object
            std::optional<ui::dialog_box> m_item_props;   ///< Program Item Properties
            std::optional<ui::dialog_box> m_group_props;  ///< Program Group Properties
            std::optional<ui::dialog_box> m_run;
            enum class props_mode : std::uint8_t { new_item, edit_item, new_group, edit_group };
            /// What the properties dialog open is for
            struct props_target {
                props_mode mode{props_mode::edit_item};
                int group{0};  ///< the group's number
                int item{-1};
            };
            props_target m_props;
            std::optional<ui::dialog_box> m_move;         ///< Move (or Copy) Program Item
            struct move_target {
                bool copy{false};
                int group{0};  ///< the group's number
                int item{-1};
            };
            move_target m_move_target;
            std::optional<ui::dialog_box> m_change_icon;
            std::vector<nkx::sdlpp::texture> m_icon_choices; ///< the file's icons, while Change Icon is open
            std::string m_icon_file;                         ///< whose they are
            /// The icon Change Icon chose for the item in Program Item Properties (applied on its OK)
            nkx::sdlpp::texture m_props_icon;
            std::string m_props_icon_path;
            int m_props_icon_index{0};
            bool m_props_icon_chosen{false};
            std::unique_ptr<ui::file_open> m_browse;
            browse_for m_browse_for{browse_for::item_command};
            std::vector<nkx::sdlpp::texture> m_retired; ///< replaced icons, freed at the next update
            nkx::ui::context* m_ui{nullptr}; ///< the toolkit's context (update() gives it)
            bool m_auto_arrange{false};
            bool m_minimize_on_use{false};
            bool m_save_settings{true};
            irect m_desktop_icon;                   ///< where the desktop put its icon (this frame)
            std::vector<group_window> m_groups; ///< back to front; the last one is active
            nkx::sdlpp::texture m_group_icon;
            nkx::sdlpp::texture m_app_icon;
            wm::drag m_drag;
            bool m_drag_is_child{false};
    };
}
