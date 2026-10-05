#pragma once

/**
 * @file shell.hh
 * @brief What the shell shows, as the installation describes it: icons (a module and an index, through shortcuts,
 * desktop.ini, CLSIDs and file associations) and the desktop's objects
 */

#include "res/installation.hh"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace win95::res {
    /// An icon: its module and its index there (negative: the icon group with resource ID -index)
    struct icon_ref {
        std::filesystem::path file;
        int index{0};

        friend bool operator==(const icon_ref&, const icon_ref&) = default;
    };

    /// SHELL32's icons the shell uses
    namespace shell_icon {
        inline constexpr int document = 0;
        inline constexpr int application = 2;
        inline constexpr int folder = 3;
        inline constexpr int my_computer = 15;
        inline constexpr int network = 17;
        inline constexpr int programs = 19;
        inline constexpr int documents = 20;
        inline constexpr int settings = 21;
        inline constexpr int find = 22;
        inline constexpr int help = 23;
        inline constexpr int run = 24;
        inline constexpr int suspend = 25;
        inline constexpr int eject = 26;
        inline constexpr int shut_down = 27;
        inline constexpr int shortcut_arrow = 29;
        inline constexpr int recycle_empty = 31;
        inline constexpr int recycle_full = 32;
        inline constexpr int control_panel = 35;
        inline constexpr int program_group = 36;
        inline constexpr int printers = 37;
        inline constexpr int favorites = 43;
        inline constexpr int log_off = 44;
    }

    /// SHELL32's icon `index`
    [[nodiscard]] icon_ref shell32_icon(const installation& inst, int index);

    /// An icon location as the registry and shortcuts write it ("C:\\WINDOWS\\SYSTEM\\shell32.dll,17",
    /// "actmovie.exe,-303"): a DOS path, or a bare name looked for in WINDOWS and WINDOWS\\SYSTEM, then in `beside`
    [[nodiscard]] std::optional<icon_ref> parse_icon_location(const installation& inst, std::string_view location,
                                                              const std::filesystem::path& beside = {});

    /// A file type's icon (HKEY_CLASSES_ROOT\\.ext, then its class's DefaultIcon); `file` for "%1" (the file's own)
    [[nodiscard]] std::optional<icon_ref> type_icon(const installation& inst, std::string_view extension,
                                                    const std::filesystem::path& file = {});

    /// True if files of the type show the shortcut arrow (its class has IsShortcut: .lnk, .pif, .url)
    [[nodiscard]] bool is_shortcut_type(const installation& inst, std::string_view extension);

    /// A CLSID's name and icon (HKEY_CLASSES_ROOT\\CLSID\\{...}); `icon_value`: DefaultIcon's value to use
    /// ("Empty", "Full"), the default one if empty
    struct class_info {
        std::string name;
        std::optional<icon_ref> icon;
    };
    [[nodiscard]] class_info clsid_info(const installation& inst, std::string_view clsid,
                                        std::string_view icon_value = {});

    /// The icon of a Start Menu or Desktop entry: a folder's (desktop.ini's class or icon, else `folder_icon` of
    /// SHELL32), a shortcut's (its icon location, else its target's), a file's (its type's)
    [[nodiscard]] icon_ref entry_icon(const installation& inst, const menu_entry& e,
                                      int folder_icon = shell_icon::folder);

    /// One of the desktop's icons
    struct desktop_object {
        std::string name;
        icon_ref icon;
        bool shortcut{false};            ///< drawn with the shortcut arrow
        std::string clsid;               ///< a shell object's ("{20D04FE0-...}" for My Computer); empty for files
        std::optional<menu_entry> entry; ///< a file's or folder's in the Desktop folder
    };

    /// The desktop's objects, in Windows' order: My Computer, Network Neighborhood, the desktop's other shell objects
    /// (the Recycle Bin, Inbox, the Internet) by name, then the Desktop folder's entries
    [[nodiscard]] std::vector<desktop_object> desktop_objects(const installation& inst);
}
