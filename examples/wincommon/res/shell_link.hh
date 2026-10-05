#pragma once

/**
 * @file shell_link.hh
 * @brief Shell links (.lnk files): what a shortcut starts, where, with which icon
 */

#include "wincommon/res/codepage.hh"

#include <nuklearpp/detail/expected.hh>

#include <cstdint>
#include <filesystem>
#include <string>

namespace wincommon::res {
    struct shell_link {
        std::string target;            ///< the file it starts, a DOS path ("C:\\WINDOWS\\CALC.EXE"); empty for a shell
                                       ///< object (My Computer, ...), which only its item ID list names
        std::string arguments;
        std::string working_directory;
        std::string description;
        std::string relative_path;     ///< the target from the link's folder
        std::string icon_location;     ///< the icon's file, if not the target's
        int icon_index{0};
        int show_command{1};           ///< SW_SHOWNORMAL 1, SW_SHOWMAXIMIZED 3, SW_SHOWMINNOACTIVE 7
        std::uint16_t hotkey{0};
    };

    /// The shell link at `path`; its ANSI strings in `cp`
    [[nodiscard]] nkx::expected<shell_link, std::string> load_shell_link(const std::filesystem::path& path, code_page cp);
}
