/**
 * @file text.cc
 * @brief Text for the keyboard: upper case in several scripts, a label's mnemonic (docs/design/toolkit.md §20.4)
 */

#include <nuklearpp/ui/keyboard.hh>

#include "mnemonic.hh"

namespace nkx::ui {
    char32_t upper_case(char32_t c) noexcept {
        if (c >= U'a' && c <= U'z') {
            return c - 32;
        }
        if (c < 0xE0) {
            return c;
        }
        if (c <= 0xFE) { // Latin-1 (not ÷)
            return c == 0xF7 ? c : c - 32;
        }
        if (c == 0xFF) {
            return 0x178;
        }
        if (c == 0x131) { // dotless ı: I (İ is the dotted one's)
            return U'I';
        }
        if (c >= 0x100 && c <= 0x17E) { // Latin Extended-A: upper and lower in pairs
            const bool odd_upper = (c >= 0x139 && c <= 0x148) || c >= 0x179;
            const bool lower = odd_upper ? (c % 2 == 0) : (c % 2 == 1);
            return lower && c != 0x138 && c != 0x149 ? c - 1 : c;
        }
        if (c >= 0x3B1 && c <= 0x3CB) { // Greek (with dialytika: ϊ, ϋ)
            return c == 0x3C2 ? 0x3A3 : c - 32;
        }
        switch (c) { // Greek with tonos
            case 0x3AC: return 0x386;
            case 0x3AD: return 0x388;
            case 0x3AE: return 0x389;
            case 0x3AF: return 0x38A;
            case 0x3CC: return 0x38C;
            case 0x3CD: return 0x38E;
            case 0x3CE: return 0x38F;
            default: break;
        }
        if (c >= 0x430 && c <= 0x44F) { // Cyrillic
            return c - 32;
        }
        if (c >= 0x450 && c <= 0x45F) {
            return c - 80;
        }
        if ((c >= 0x460 && c <= 0x481) || (c >= 0x48A && c <= 0x4BF) || (c >= 0x4D0 && c <= 0x52F)) {
            return c % 2 == 1 ? c - 1 : c;
        }
        if (c >= 0x4C1 && c <= 0x4CE) {
            return c % 2 == 0 ? c - 1 : c;
        }
        if (c == 0x4CF) { // palochka
            return 0x4C0;
        }
        return c;
    }

    char32_t mnemonic_of(std::string_view text) noexcept {
        return mnemonic_letter(text);
    }

    std::string without_mnemonic(std::string_view text) {
        return parse_mnemonic(text).plain;
    }
}
