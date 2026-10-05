#pragma once

/**
 * @file registry.hh
 * @brief Windows 95's registry files (USER.DAT, SYSTEM.DAT: the "CREG" format), read-only: keys by path, their
 * values and subkeys
 *
 * The file is a key tree ("RGKN": nodes with a parent, a first child and a next sibling, and the number of the
 * key's record in a data block) and data blocks ("RGDB": each key's name and its values). Names and string values
 * are in the system's code page.
 */

#include "wincommon/res/codepage.hh"

#include <nuklearpp/detail/expected.hh>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wincommon::res {
    class registry {
        public:
            /// The registry file at `path`; its text in `cp`
            [[nodiscard]] static nkx::expected<registry, std::string> load(const std::filesystem::path& path,
                                                                           code_page cp);

            struct value {
                std::string name;        ///< empty: the key's default value
                std::uint32_t type{0};   ///< REG_SZ 1, REG_BINARY 3, REG_DWORD 4, ...
                std::vector<std::uint8_t> data;
            };

            /// The key at `path` ("Control Panel\\desktop": names joined by '\\', ignoring case; from the root's
            /// first level for USER.DAT, whose only key is ".Default"), its values; empty if there is none
            [[nodiscard]] std::vector<value> values(std::string_view path) const;
            [[nodiscard]] std::vector<std::string> subkeys(std::string_view path) const;
            [[nodiscard]] bool has_key(std::string_view path) const;

            /// A string value (REG_SZ) as UTF-8, or nullopt
            [[nodiscard]] std::optional<std::string> string(std::string_view path, std::string_view name) const;
            /// A DWORD value (REG_DWORD, or 4 binary bytes), or nullopt
            [[nodiscard]] std::optional<std::uint32_t> dword(std::string_view path, std::string_view name) const;

        private:
            struct node {
                std::string name;
                std::vector<value> values;
                std::vector<std::size_t> children;
            };
            [[nodiscard]] const node* find(std::string_view path) const;

            std::vector<node> m_nodes; ///< [0]: the root
            code_page m_cp{code_page::windows_1252};
    };
}
