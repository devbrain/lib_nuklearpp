#pragma once

/**
 * @file codepage.hh
 * @brief Windows' ANSI code pages to UTF-8: 16-bit resources, .GRP and .INI files keep text in the system's code
 * page (1252 Western, 1251 Cyrillic); 32-bit resources are UTF-16 (libexe gives them as UTF-8)
 */

#include <cstdint>
#include <string>
#include <string_view>

namespace wincommon::res {
    enum class code_page : std::uint16_t {
        windows_1252 = 1252, ///< Western (an English or German Windows)
        windows_1251 = 1251, ///< Cyrillic (a Russian Windows)
    };

    /// `text` in code page `cp` as UTF-8
    [[nodiscard]] std::string ansi_to_utf8(std::string_view text, code_page cp = code_page::windows_1252);
}
