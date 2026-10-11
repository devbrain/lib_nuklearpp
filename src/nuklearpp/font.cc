/**
 * @file font.cc
 * @brief Text measured in a font: ellipsizing and wrapping
 */

#include <nuklearpp/font.hh>

#include <vector>

namespace nkx {
    std::string ellipsize(font_ref font, std::string_view text, float max_width) {
        if (text_width(font, text) <= max_width) {
            return std::string(text);
        }
        constexpr std::string_view dots = "...";
        const float dots_w = text_width(font, dots);
        if (dots_w > max_width) {
            // Not even "...": as many dots as fit, or nothing
            std::size_t n = dots.size();
            while (n > 0 && text_width(font, dots.substr(0, n)) > max_width) {
                --n;
            }
            return std::string(dots.substr(0, n));
        }
        // The longest run of whole UTF-8 characters that fits before "...": its prefixes measured in place (no
        // string built per try), by halving between the character boundaries
        std::vector<std::size_t> ends; // where each character ends
        for (std::size_t i = 1; i <= text.size(); ++i) {
            if (i == text.size() || (static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) {
                ends.push_back(i);
            }
        }
        std::size_t low = 0, high = ends.size(); // characters: `low` fit, `high + 1` don't (or the whole)
        while (low < high) {
            const std::size_t mid = (low + high + 1) / 2;
            if (text_width(font, text.substr(0, ends[mid - 1])) + dots_w <= max_width) {
                low = mid;
            } else {
                high = mid - 1;
            }
        }
        std::string out(text.substr(0, low == 0 ? 0 : ends[low - 1]));
        out += dots;
        return out;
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
                    fit = paragraph.size(); // (an empty paragraph: one empty line; a word too wide is taken whole)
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
