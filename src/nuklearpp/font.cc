/**
 * @file font.cc
 * @brief Text measured in a font: ellipsizing and wrapping (docs/design/toolkit.md §30.6)
 */

#include <nuklearpp/font.hh>

namespace nkx {
    std::string ellipsize(font_ref font, std::string_view text, float max_width) {
        if (text_width(font, text) <= max_width) {
            return std::string(text);
        }
        std::string cut(text);
        while (!cut.empty()) {
            // Drop a whole UTF-8 character
            std::size_t n = cut.size() - 1;
            while (n > 0 && (static_cast<unsigned char>(cut[n]) & 0xC0) == 0x80) {
                --n;
            }
            cut.resize(n);
            if (text_width(font, cut + "...") <= max_width) {
                break;
            }
        }
        return cut + "...";
    }

    std::vector<std::string_view> wrap_text(font_ref font, std::string_view text, float max_width) {
        std::vector<std::string_view> lines;
        std::size_t start = 0;
        while (start <= text.size()) {
            const std::size_t nl = text.find('\n', start);
            const std::string_view paragraph = text.substr(start, nl == std::string_view::npos ? std::string_view::npos
                                                                                               : nl - start);
            // Greedy: as many words as fit
            std::size_t from = 0;
            while (true) {
                std::size_t end = from;
                std::size_t fit = from;
                while (end < paragraph.size()) {
                    std::size_t next = paragraph.find(' ', end + 1);
                    if (next == std::string_view::npos) {
                        next = paragraph.size();
                    }
                    if (fit > from && text_width(font, paragraph.substr(from, next - from)) > max_width) {
                        break;
                    }
                    fit = next;
                    end = next;
                }
                if (fit == from) {
                    fit = paragraph.size(); // nothing fits: one long line
                }
                lines.push_back(paragraph.substr(from, fit - from));
                from = fit;
                while (from < paragraph.size() && paragraph[from] == ' ') {
                    ++from;
                }
                if (from >= paragraph.size()) {
                    break;
                }
            }
            if (nl == std::string_view::npos) {
                break;
            }
            start = nl + 1;
        }
        return lines;
    }
}
