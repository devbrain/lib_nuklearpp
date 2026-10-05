#pragma once

/**
 * @file ini_file.hh
 * @brief Windows 3.x .INI files: sections of key=value lines, names compared ignoring case
 */

#include <nuklearpp/detail/expected.hh>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace wincommon::res {
    class ini_file {
        public:
            struct section {
                std::string name;
                std::vector<std::pair<std::string, std::string>> entries; ///< in file order
            };

            /// Parses the text of an .INI file. Lines are `[Section]`, `key=value` or comments (`;`); keys before
            /// any section and malformed lines are ignored. Keys and values are trimmed.
            [[nodiscard]] static ini_file parse(std::string_view text);

            [[nodiscard]] static nkx::expected<ini_file, std::string> load(const std::filesystem::path& path);

            /// The value of `key` in `section`, or nullopt; the first one if the key repeats
            [[nodiscard]] std::optional<std::string> get(std::string_view section, std::string_view key) const;

            /// The section named `name`, or null
            [[nodiscard]] const section* find(std::string_view name) const;

            [[nodiscard]] const std::vector<section>& sections() const noexcept { return m_sections; }

            /// Sets `key` in `section` (both are created when missing)
            void set(std::string_view section, std::string_view key, std::string_view value);

            /// The file's text, as Windows writes it (CRLF line ends)
            [[nodiscard]] std::string to_text() const;

        private:
            std::vector<section> m_sections;
    };

    /// True if the two strings are equal ignoring ASCII case
    [[nodiscard]] bool equal_ignoring_case(std::string_view a, std::string_view b) noexcept;
}
