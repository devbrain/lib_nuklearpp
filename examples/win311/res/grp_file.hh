#pragma once

/**
 * @file grp_file.hh
 * @brief Program Manager's group files (.GRP, signature "PMCC"): the group, its items and their icons
 *
 * Layout (all little-endian, offsets from the start of the file):
 * - header: "PMCC", checksum, size of the group data, show command, normal rectangle, minimized position,
 *   offset of the name, icon width and height, icon format (planes, bits per pixel), reserved, item count, then
 *   one offset per item slot (0 = an empty slot);
 * - item: position, icon index in its file, the sizes and offsets of the icon's header, AND mask and XOR
 *   bitmap, and the offsets of the name, command line and icon file;
 * - after the group data, tagged records: 0x8101 working directory, 0x8102 shortcut key, 0x8103 run minimized,
 *   0xFFFF end.
 *
 * The icons are stored as the display driver keeps them: for VGA, four 1-bit planes per scanline (a 16-color
 * picture), rows top to bottom.
 */

#include "res/image.hh"

#include <nuklearpp/detail/expected.hh>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "wincommon/res/codepage.hh"

namespace win311::res {
    using wincommon::res::ansi_to_utf8;
    using wincommon::res::code_page;

    struct grp_point {
        int x{0};
        int y{0};
    };

    struct grp_rect {
        int left{0};
        int top{0};
        int right{0};
        int bottom{0};
    };

    struct group_item {
        std::string name;              ///< the title under the icon (UTF-8)
        std::string command;           ///< the command line
        std::string icon_path;         ///< the file the icon came from
        std::string working_directory; ///< empty if none
        int icon_index{0};             ///< the icon's position in icon_path
        grp_point position;            ///< in the group window's client area
        std::uint16_t hotkey{0};       ///< the shortcut key, 0 for none
        bool run_minimized{false};
        rgba_image icon;               ///< the icon as stored in the group
    };

    struct group {
        std::string name;
        int show{1};                   ///< SW_SHOWNORMAL (1), SW_SHOWMINIMIZED (2), SW_SHOWMAXIMIZED (3), ...
        grp_rect normal;               ///< the window's normal position in Program Manager's client area
        grp_point minimized_at;        ///< where its icon goes when minimized; -1, -1 for automatic
        int icon_width{32};
        int icon_height{32};
        std::vector<std::optional<group_item>> slots; ///< the item slots, in file order
    };

    [[nodiscard]] nkx::expected<group, std::string> parse_grp(std::span<const std::uint8_t> data);
    [[nodiscard]] nkx::expected<group, std::string> load_grp(const std::filesystem::path& path);

}
