#pragma once

/**
 * @file installation.hh
 * @brief A Windows 3.x installation (its WINDOWS directory), read, never written: files found ignoring case,
 * DOS paths mapped into it, its .INI files, Program Manager's groups, the modules whose resources we use, and
 * fonts resolved the way Windows resolves them
 */

#include "res/grp_file.hh"
#include "res/ini_file.hh"
#include "res/ne_module.hh"

#include <nuklearpp/detail/expected.hh>

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace win311::res {
    /// A font in a .FON file: the file and the font's index in it
    struct font_location {
        std::filesystem::path path;
        std::size_t index{0};
        std::string face;      ///< as the file names it
        int point_size{0};
        int pixel_height{0};
    };

    /// One of Program Manager's groups, as PROGMAN.INI lists it
    struct group_ref {
        int number{0};               ///< N of its GroupN= key
        std::filesystem::path path;  ///< in the installation
    };

    class installation {
        public:
            /// Opens the WINDOWS directory at `dir` (it must hold WIN.INI and PROGMAN.EXE)
            [[nodiscard]] static nkx::expected<installation, std::string> open(const std::filesystem::path& dir);

            [[nodiscard]] const std::filesystem::path& windows_dir() const noexcept { return m_dir; }

            /// The file `name` in the WINDOWS directory or its SYSTEM subdirectory, found ignoring case
            [[nodiscard]] std::optional<std::filesystem::path> find(std::string_view name) const;

            /// A DOS path from the installation's files ("C:\WINDOWS\MAIN.GRP") as a path in the installation;
            /// nullopt for files outside it
            [[nodiscard]] std::optional<std::filesystem::path> map_dos_path(std::string_view dos_path) const;

            [[nodiscard]] const ini_file& win_ini() const noexcept { return m_win_ini; }
            [[nodiscard]] const ini_file& system_ini() const noexcept { return m_system_ini; }
            [[nodiscard]] const ini_file& progman_ini() const noexcept { return m_progman_ini; }

            /// Program Manager's groups, in PROGMAN.INI's [Settings] Order= (back to front), then any others
            [[nodiscard]] std::vector<group_ref> groups() const;

            /// The executable or DLL `name` (e.g. "PROGMAN.EXE", "VGA.DRV"), opened once
            [[nodiscard]] nkx::expected<ne_module, std::string> module(std::string_view name) const;

            /// The display driver (SYSTEM.INI [boot] display.drv): the system bitmaps and cursors
            [[nodiscard]] nkx::expected<ne_module, std::string> display_driver() const;

            /// The font for `face` at `point_size`: FontSubstitutes applied, then WIN.INI [fonts]; "System" is
            /// SYSTEM.INI [boot] fonts.fon. The size closest to `point_size` in the file.
            [[nodiscard]] nkx::expected<font_location, std::string> font(std::string_view face, int point_size) const;

        private:
            std::filesystem::path m_dir;
            std::map<std::string, std::filesystem::path> m_files; ///< upper-case name -> path (WINDOWS, then SYSTEM)
            ini_file m_win_ini;
            ini_file m_system_ini;
            ini_file m_progman_ini;
            mutable std::map<std::string, ne_module> m_modules;
    };
}
