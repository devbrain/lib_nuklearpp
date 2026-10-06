#pragma once

/**
 * @file installation.hh
 * @brief A Windows 95 installation, read at run time and never written: its WINDOWS directory, its code page, its
 * registry, its modules, its shell folders (the Start Menu, the Desktop) and the shortcuts in them
 */

#include "wincommon/res/codepage.hh"
#include "wincommon/res/exe_module.hh"
#include "wincommon/res/ini_file.hh"
#include "wincommon/res/registry.hh"
#include "wincommon/res/shell_link.hh"

#include <nuklearpp/detail/expected.hh>

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace win95::res {
    using wincommon::res::code_page;
    using wincommon::res::exe_module;
    using wincommon::res::ini_file;
    using wincommon::res::registry;
    using wincommon::res::rgba_image;
    using wincommon::res::shell_link;

    /// A raster font found in the Fonts folder: its file and its index there
    struct font_location {
        std::filesystem::path path;
        std::size_t index{0};
        int pixel_height{0};
    };

    /// A Start Menu entry: a folder (a submenu) or an item (a shortcut, a .pif, a .url)
    struct menu_entry {
        std::string name;                    ///< as shown: the file's name without its extension
        std::filesystem::path file;
        bool folder{false};
        std::vector<menu_entry> children;    ///< a folder's: folders first, then items, each by name
        std::optional<shell_link> link;      ///< a .lnk's
    };

    class installation {
        public:
            /// The WINDOWS directory at `dir` (it must hold WIN.INI, EXPLORER.EXE and USER.DAT)
            [[nodiscard]] static nkx::expected<installation, std::string> open(const std::filesystem::path& dir);

            [[nodiscard]] const std::filesystem::path& windows_dir() const noexcept { return m_dir; }
            /// Drive C:'s root: the directory above WINDOWS
            [[nodiscard]] std::filesystem::path drive_root() const { return m_dir.parent_path(); }
            /// The system's code page, from its language (WIN.INI [intl] sLanguage)
            [[nodiscard]] code_page codepage() const noexcept { return m_cp; }

            [[nodiscard]] const ini_file& win_ini() const noexcept { return m_win_ini; }
            [[nodiscard]] const registry& user() const noexcept { return m_user; }     ///< USER.DAT
            [[nodiscard]] const registry& system() const noexcept { return m_system; } ///< SYSTEM.DAT

            /// The file `name` in WINDOWS or WINDOWS\\SYSTEM, ignoring case
            [[nodiscard]] std::optional<std::filesystem::path> find(std::string_view name) const;
            /// The module `name` ("EXPLORER.EXE", "SHELL32.DLL"), opened once, its 16-bit text in the code page
            [[nodiscard]] nkx::expected<exe_module, std::string> module(std::string_view name) const;
            /// The module at `path` (anywhere on the disk), opened once
            [[nodiscard]] nkx::expected<exe_module, std::string> module_at(const std::filesystem::path& path) const;

            /// The raster font of `face` ("MS Sans Serif") nearest `height` (a LOGFONT's: negative, the characters'
            /// height in pixels at `dpi`, matched by points; positive, the cell's, matched by pixels), as GDI picks
            /// it from the .FON files in the Fonts folder
            [[nodiscard]] nkx::expected<font_location, std::string> font(std::string_view face, int height,
                                                                         int dpi = 96) const;

            /// A DOS path on drive C: ("C:\\WINDOWS\\Главное меню") as a path in the installation, ignoring case;
            /// nullopt for other drives and for what isn't there
            [[nodiscard]] std::optional<std::filesystem::path> map_dos_path(std::string_view dos_path) const;
            /// A shell folder ("Start Menu", "Desktop", "Programs", "Favorites"), from the registry's Shell Folders
            [[nodiscard]] std::optional<std::filesystem::path> shell_folder(std::string_view name) const;

            /// The Start Menu's folder, read as a tree
            [[nodiscard]] menu_entry start_menu() const;
            /// The Desktop folder's entries
            [[nodiscard]] std::vector<menu_entry> desktop_entries() const;

        private:
            std::filesystem::path m_dir;
            code_page m_cp{code_page::windows_1252};
            std::map<std::string, std::filesystem::path> m_files; ///< upper-case name -> path (WINDOWS, then SYSTEM)
            ini_file m_win_ini;
            registry m_user;
            registry m_system;
            mutable std::map<std::string, exe_module> m_modules;
            struct font_face {
                std::string name;
                font_location where;
                int point_size{0};
            };
            mutable std::optional<std::vector<font_face>> m_fonts; ///< the Fonts folder's raster faces, read once
    };

    /// `s` lower-cased: ASCII and Cyrillic (Windows' file names compare so)
    [[nodiscard]] std::string fold_case(std::string_view s);
    /// A folder read as menu entries (`cp`: its shortcuts' code page): its subfolders and its shortcuts, programs
    /// and Internet shortcuts, recursively
    [[nodiscard]] menu_entry read_menu_folder(const std::filesystem::path& dir, code_page cp);

    /// A folder's entries as a folder window shows them: its subfolders, then all its files (desktop.ini and the like
    /// left out), each by name, not recursively; shortcuts named without .lnk, .pif and .url, others with their
    /// extension shown unless Explorer hides known ones (`hide_extensions`)
    [[nodiscard]] std::vector<menu_entry> read_folder(const std::filesystem::path& dir, code_page cp,
                                                      bool hide_extensions = true);
}
