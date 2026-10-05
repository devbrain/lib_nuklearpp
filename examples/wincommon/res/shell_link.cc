/**
 * @file shell_link.cc
 * @brief Shell links: the header, the item ID list (skipped), the link info (the local path), the strings
 */

#include "wincommon/res/shell_link.hh"

#include <fstream>
#include <iterator>
#include <span>
#include <vector>

namespace wincommon::res {
    namespace {
        [[nodiscard]] std::uint16_t u16(std::span<const std::uint8_t> d, std::size_t at) {
            return at + 2 <= d.size() ? static_cast<std::uint16_t>(d[at] | (d[at + 1] << 8)) : 0;
        }
        [[nodiscard]] std::uint32_t u32(std::span<const std::uint8_t> d, std::size_t at) {
            return at + 4 <= d.size() ? static_cast<std::uint32_t>(u16(d, at) | (u16(d, at + 2) << 16)) : 0;
        }

        /// A NUL-terminated ANSI string at `at`
        [[nodiscard]] std::string c_string(std::span<const std::uint8_t> d, std::size_t at, code_page cp) {
            std::string raw;
            for (std::size_t i = at; i < d.size() && d[i] != 0; ++i) {
                raw += static_cast<char>(d[i]);
            }
            return ansi_to_utf8(raw, cp);
        }

        // The link's flags
        constexpr std::uint32_t has_id_list = 0x01, has_link_info = 0x02, has_name = 0x04, has_relative_path = 0x08,
                                has_working_dir = 0x10, has_arguments = 0x20, has_icon_location = 0x40,
                                is_unicode = 0x80;
    }

    nkx::expected<shell_link, std::string> load_shell_link(const std::filesystem::path& path, code_page cp) {
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            return nkx::make_unexpected("can't open " + path.string());
        }
        const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const std::span<const std::uint8_t> d(bytes);
        if (d.size() < 0x4C || u32(d, 0) != 0x4C) {
            return nkx::make_unexpected(path.filename().string() + ": not a shell link");
        }
        shell_link link;
        const std::uint32_t flags = u32(d, 0x14);
        link.icon_index = static_cast<std::int32_t>(u32(d, 0x38));
        link.show_command = static_cast<int>(u32(d, 0x3C));
        link.hotkey = u16(d, 0x40);
        std::size_t at = 0x4C;
        if ((flags & has_id_list) != 0) {
            at += 2u + u16(d, at);
        }
        if ((flags & has_link_info) != 0) {
            const std::uint32_t size = u32(d, at);
            const std::uint32_t info_flags = u32(d, at + 8);
            if ((info_flags & 0x01) != 0) { // a local path, and its suffix
                // LinkInfo: size, header size, flags, then the offsets of the volume, the local base path, the
                // network link and the common path suffix
                link.target = c_string(d, at + u32(d, at + 16), cp) + c_string(d, at + u32(d, at + 24), cp);
            }
            at += size;
        }
        // The strings: a count of characters, then the characters (UTF-16 with is_unicode, else ANSI)
        const auto next_string = [&]() {
            const std::uint16_t count = u16(d, at);
            at += 2;
            std::string out;
            if ((flags & is_unicode) != 0) {
                for (std::uint16_t i = 0; i < count; ++i) {
                    const char32_t u = u16(d, at + 2u * i);
                    if (u < 0x80) {
                        out += static_cast<char>(u);
                    } else if (u < 0x800) {
                        out += static_cast<char>(0xC0 | (u >> 6));
                        out += static_cast<char>(0x80 | (u & 0x3F));
                    } else {
                        out += static_cast<char>(0xE0 | (u >> 12));
                        out += static_cast<char>(0x80 | ((u >> 6) & 0x3F));
                        out += static_cast<char>(0x80 | (u & 0x3F));
                    }
                }
                at += 2u * count;
            } else {
                const std::size_t end = std::min(d.size(), at + count);
                out = ansi_to_utf8(std::string(d.begin() + static_cast<std::ptrdiff_t>(std::min(at, d.size())),
                                               d.begin() + static_cast<std::ptrdiff_t>(end)),
                                   cp);
                at += count;
            }
            return out;
        };
        if ((flags & has_name) != 0) link.description = next_string();
        if ((flags & has_relative_path) != 0) link.relative_path = next_string();
        if ((flags & has_working_dir) != 0) link.working_directory = next_string();
        if ((flags & has_arguments) != 0) link.arguments = next_string();
        if ((flags & has_icon_location) != 0) link.icon_location = next_string();
        return link;
    }
}
