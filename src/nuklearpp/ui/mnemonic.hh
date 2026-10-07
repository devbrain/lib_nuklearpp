#pragma once

/**
 * @file mnemonic.hh
 * @brief A label's `&` marks, scanned once (internal; docs/design/toolkit.md §20.2): `&&` is a literal `&`, `&X` marks
 * X (the first only), a trailing `&` stays
 */

#include <nuklearpp/ui/keyboard.hh>

#include "common.hh"

#include <string>
#include <string_view>

namespace nkx::ui {
    /// A label without its marks, and its marked letter
    struct parsed_mnemonic {
        std::string plain;                      ///< the text as drawn
        std::size_t mark{std::string::npos};    ///< the marked letter's first byte in `plain`, or npos
        char32_t letter{0};                     ///< the marked letter, upper case (0: none)
    };

    [[nodiscard]] inline parsed_mnemonic parse_mnemonic(std::string_view text) {
        parsed_mnemonic out;
        out.plain.reserve(text.size());
        std::size_t source = 0; // the marked letter's byte in `text`: decoded there, as mnemonic_letter does
        for (std::size_t i = 0; i < text.size(); ++i) {
            if (text[i] == '&' && i + 1 < text.size()) {
                ++i;
                if (text[i] != '&' && out.mark == std::string::npos) {
                    out.mark = out.plain.size();
                    source = i;
                }
            }
            out.plain.push_back(text[i]);
        }
        if (out.mark != std::string::npos) {
            out.letter = upper_case(decode_utf8(text.substr(source)));
        }
        return out;
    }

    /// The marked letter only, upper case, without allocating (0: none)
    [[nodiscard]] inline char32_t mnemonic_letter(std::string_view text) noexcept {
        for (std::size_t i = 0; i + 1 < text.size(); ++i) {
            if (text[i] == '&') {
                if (text[i + 1] == '&') {
                    ++i;
                    continue;
                }
                return upper_case(decode_utf8(text.substr(i + 1)));
            }
        }
        return 0;
    }

    /// The marked letter's offset from the text's start and its width, in `font` (both 0 without a mark)
    struct mnemonic_span {
        float before{0};
        float width{0};
        bool any{false};
    };

    [[nodiscard]] inline mnemonic_span span_of(const struct nk_user_font* font, const parsed_mnemonic& m) {
        if (m.mark == std::string::npos) {
            return {};
        }
        const std::string_view plain(m.plain);
        return {text_width(font, plain.substr(0, m.mark)),
                text_width(font, plain.substr(m.mark, utf8_length(plain[m.mark]))), true};
    }
}
