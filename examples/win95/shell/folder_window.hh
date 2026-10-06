#pragma once

/**
 * @file folder_window.hh
 * @brief A folder window, as Windows 95 with Internet Explorer 4's shell shows one: a framed window with its small
 * icon and title, the menu bar of SHDOCVW.DLL's folder frame (menu 263), the folder's objects as large icons on
 * white, and a status bar with their count
 *
 * My Computer is a folder of the drives, Control Panel and Printers; a drive or a directory is a folder of its
 * subdirectories and files. A double click opens an object: a directory in a new window.
 */

#include "look/paint.hh"
#include "look/scrollbar.hh"
#include "look/theme.hh"
#include "res/installation.hh"
#include "res/shell.hh"

#include <nuklearpp/ui/ui.hh>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace win95::shell {
    /// An object a folder window shows
    struct folder_object {
        std::string name;
        res::icon_ref icon;
        bool shortcut{false};
        std::optional<std::filesystem::path> path; ///< a directory or a file; none for shell objects
    };

    /// What happened in a folder window this frame
    struct folder_events {
        bool closed{false};
        bool about{false};                        ///< Help > About
        std::optional<std::filesystem::path> open; ///< a directory double-clicked
    };

    class folder_window {
        public:
            /// The window `name` (unique), titled `title`, with `icon`, showing `objects`
            folder_window(std::string name, std::string title, res::icon_ref icon, std::vector<folder_object> objects);

            /// My Computer: the floppy drive, drive C:, Control Panel, Printers
            [[nodiscard]] static folder_window my_computer(const res::installation& inst, std::string name);
            /// The directory `dir`
            [[nodiscard]] static folder_window directory(const res::installation& inst, std::string name,
                                                         const std::filesystem::path& dir);

            /// Builds it (a toolkit framed window), at the frame's top level
            folder_events build(nkx::ui::context& ui, const look::theme& t, const res::installation& inst);

            [[nodiscard]] const std::string& name() const noexcept { return m_name; }
            [[nodiscard]] const std::string& title() const noexcept { return m_title; }
            [[nodiscard]] const res::icon_ref& icon() const noexcept { return m_icon; }
            [[nodiscard]] nkx::ui::window_state& state() noexcept { return m_state; }
            /// Shows it again as it was before it was hidden (normal or maximized)
            void restore() noexcept { m_state.show = m_shown_as; }
            [[nodiscard]] const std::optional<std::filesystem::path>& path() const noexcept { return m_path; }

        private:
            /// The objects in large icons, in rows from the top left; true on a double click (`m_selected`'s)
            bool objects_view(nkx::ui::context& ui, const look::theme& t, look::irect view);

            std::string m_name;
            std::string m_title;
            res::icon_ref m_icon;
            std::vector<folder_object> m_objects;
            std::vector<std::vector<std::string>> m_lines; ///< the titles, wrapped (on first build)
            std::optional<std::filesystem::path> m_path;
            nkx::ui::window_state m_state;
            nkx::ui::show_state m_shown_as{nkx::ui::show_state::normal}; ///< before it was hidden
            std::optional<std::size_t> m_selected;
            nkx::ui::scrollbar_state m_bar{nkx::ui::scroll_axis::vertical};
            // Read on first build: the menu bar's template, the status bar's text
            bool m_resources_read{false};
            std::vector<wincommon::res::menu_item> m_menu;
            std::string m_count_format{"Objects: %s"};
    };
}
