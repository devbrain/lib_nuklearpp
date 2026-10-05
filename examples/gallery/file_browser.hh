#pragma once

/**
 * @file file_browser.hh
 * @brief "File Browser" (after Nuklear's demo/common/file_browser.c), on the toolkit: the path as a toolbar, the
 * special places and the directory's contents in a splitter, the contents as a sortable list with the icons of
 * Nuklear's examples, a status bar
 */

#include "media.hh"

#include <nuklearpp/nuklearpp.hh>
#include <nuklearpp/ui/ui.hh>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace gallery {
    class file_browser_window {
        public:
            file_browser_window(); ///< opens the home directory

            void draw(nkx::ui::context& ui, bool& open, const media& m);

        private:
            struct entry {
                std::string name;
                bool directory{false};
                std::uintmax_t size{0};
                std::string type; ///< "Folder", or the extension
            };

            /// Lists `path`; unreadable entries (or a directory that can't be read) are left out
            void open_directory(const std::filesystem::path& path);
            /// Sorts the entries by the list's header (folders first)
            void sort(int column, bool ascending);

            std::filesystem::path m_home;
            std::filesystem::path m_desktop;
            std::filesystem::path m_directory;
            std::vector<entry> m_entries;
            int m_sorted_by{-1};
            bool m_sorted_ascending{true};
            std::filesystem::path m_selected; ///< the file selected last
            std::string m_status;
    };
}
