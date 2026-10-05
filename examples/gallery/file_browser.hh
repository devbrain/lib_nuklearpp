#pragma once

/**
 * @file file_browser.hh
 * @brief "File Browser" (Nuklear's demo/common/file_browser.c): std::filesystem listings, with the icons of
 * Nuklear's examples
 */

#include "media.hh"

#include <nuklearpp/nuklearpp.hh>

#include <filesystem>
#include <string>
#include <vector>

namespace gallery {
    class file_browser_window {
        public:
            file_browser_window(); ///< opens the home directory

            void draw(nkx::context_ref ctx, bool& open, const media& m);

        private:
            /// Lists `path`; unreadable entries (or a directory that can't be read) are left out
            void open_directory(const std::filesystem::path& path);

            std::filesystem::path m_home;
            std::filesystem::path m_desktop;
            std::filesystem::path m_directory;
            std::vector<std::string> m_directories; ///< names in m_directory, sorted ignoring case
            std::vector<std::string> m_files;
            std::filesystem::path m_selected; ///< the file clicked last
            std::string m_status;
    };
}
