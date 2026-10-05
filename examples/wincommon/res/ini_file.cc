/**
 * @file ini_file.cc
 * @brief Reading and writing .INI files
 */

#include "wincommon/res/ini_file.hh"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>

namespace wincommon::res {
    namespace {
        [[nodiscard]] std::string_view trim(std::string_view s) {
            while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
            while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
            return s;
        }
    }

    bool equal_ignoring_case(std::string_view a, std::string_view b) noexcept {
        return std::ranges::equal(a, b, [](char x, char y) {
            return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
        });
    }

    ini_file ini_file::parse(std::string_view text) {
        ini_file ini;
        section* current = nullptr;
        while (!text.empty()) {
            const std::size_t end = text.find('\n');
            std::string_view line = trim(text.substr(0, end));
            text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
            if (line.empty() || line.front() == ';') {
                continue;
            }
            if (line.front() == '[') {
                const std::size_t close = line.find(']');
                if (close == std::string_view::npos) {
                    continue;
                }
                const std::string_view name = trim(line.substr(1, close - 1));
                current = const_cast<section*>(ini.find(name));
                if (current == nullptr) {
                    current = &ini.m_sections.emplace_back(section{std::string(name), {}});
                }
                continue;
            }
            const std::size_t eq = line.find('=');
            if (current == nullptr || eq == std::string_view::npos) {
                continue;
            }
            current->entries.emplace_back(std::string(trim(line.substr(0, eq))), std::string(trim(line.substr(eq + 1))));
        }
        return ini;
    }

    nkx::expected<ini_file, std::string> ini_file::load(const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            return nkx::make_unexpected("can't open " + path.string());
        }
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        return parse(text);
    }

    const ini_file::section* ini_file::find(std::string_view name) const {
        const auto it = std::ranges::find_if(m_sections, [&](const section& s) { return equal_ignoring_case(s.name, name); });
        return it == m_sections.end() ? nullptr : &*it;
    }

    std::optional<std::string> ini_file::get(std::string_view section_name, std::string_view key) const {
        if (const section* s = find(section_name)) {
            for (const auto& [k, v] : s->entries) {
                if (equal_ignoring_case(k, key)) {
                    return v;
                }
            }
        }
        return std::nullopt;
    }

    void ini_file::set(std::string_view section_name, std::string_view key, std::string_view value) {
        auto* s = const_cast<section*>(find(section_name));
        if (s == nullptr) {
            s = &m_sections.emplace_back(section{std::string(section_name), {}});
        }
        for (auto& [k, v] : s->entries) {
            if (equal_ignoring_case(k, key)) {
                v = value;
                return;
            }
        }
        s->entries.emplace_back(std::string(key), std::string(value));
    }

    std::string ini_file::to_text() const {
        std::string text;
        for (std::size_t i = 0; i < m_sections.size(); ++i) {
            if (i > 0) {
                text += "\r\n";
            }
            text += "[" + m_sections[i].name + "]\r\n";
            for (const auto& [k, v] : m_sections[i].entries) {
                text += k + "=" + v + "\r\n";
            }
        }
        return text;
    }
}
