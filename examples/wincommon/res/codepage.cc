/**
 * @file codepage.cc
 * @brief Windows' ANSI code pages to UTF-8
 */

#include "wincommon/res/codepage.hh"

#include <array>

namespace wincommon::res {
    namespace {
        // Windows-1252's 0x80-0x9F; the rest of its upper half is Latin-1
        constexpr std::array<char32_t, 32> cp1252_c1{
            0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039,
            0x0152, 0x008D, 0x017D, 0x008F, 0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
            0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
        };

        // Windows-1251's 0x80-0xBF; 0xC0-0xFF are А-я (U+0410-U+044F)
        constexpr std::array<char32_t, 64> cp1251_high{
            0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021, 0x20AC, 0x2030, 0x0409, 0x2039,
            0x040A, 0x040C, 0x040B, 0x040F, 0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
            0x0098, 0x2122, 0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F, 0x00A0, 0x040E, 0x045E, 0x0408,
            0x00A4, 0x0490, 0x00A6, 0x00A7, 0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407,
            0x00B0, 0x00B1, 0x0406, 0x0456, 0x0491, 0x00B5, 0x00B6, 0x00B7, 0x0451, 0x2116, 0x0454, 0x00BB,
            0x0458, 0x0405, 0x0455, 0x0457,
        };

        // A whole upper half: the 0x80-0x9F (1252) or 0x80-0xBF (1251) table, then the rest by rule
        constexpr std::array<char32_t, 128> make_upper(code_page cp) {
            std::array<char32_t, 128> high{};
            for (unsigned b = 0x80; b <= 0xFF; ++b) {
                char32_t u = b;
                if (cp == code_page::windows_1251) {
                    u = b >= 0xC0 ? 0x0410 + (b - 0xC0u) : cp1251_high[b - 0x80u];
                } else if (b < 0xA0) {
                    u = cp1252_c1[b - 0x80u];
                }
                high[b - 0x80u] = u;
            }
            return high;
        }

        constexpr std::array<char32_t, 128> upper_1252 = make_upper(code_page::windows_1252);
        constexpr std::array<char32_t, 128> upper_1251 = make_upper(code_page::windows_1251);

        void put_utf8(std::string& out, char32_t cp) {
            if (cp < 0x80) {
                out += static_cast<char>(cp);
            } else if (cp < 0x800) {
                out += static_cast<char>(0xC0 | (cp >> 6));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            } else {
                out += static_cast<char>(0xE0 | (cp >> 12));
                out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            }
        }
    }

    const std::array<char32_t, 128>& upper_half(code_page cp) {
        return cp == code_page::windows_1251 ? upper_1251 : upper_1252;
    }

    std::string ansi_to_utf8(std::string_view text, code_page cp) {
        std::string out;
        out.reserve(text.size());
        for (const char ch : text) {
            const auto b = static_cast<unsigned char>(ch);
            put_utf8(out, b < 0x80 ? char32_t{b} : upper_half(cp)[b - 0x80u]);
        }
        return out;
    }
}
