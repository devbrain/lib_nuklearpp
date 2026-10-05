/**
 * @file installation.cc
 * @brief Finding things in a Windows 3.x installation
 */

#include "res/installation.hh"

#include <onyx_font/font_factory.hh>

#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdlib>
#include <exception>
#include <sstream>
#include <system_error>

namespace win311::res {
    namespace {
        [[nodiscard]] std::string upper(std::string_view s) {
            std::string out(s);
            std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
            return out;
        }

        void index_directory(const std::filesystem::path& dir, std::map<std::string, std::filesystem::path>& files) {
            std::error_code ec;
            for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
                std::error_code type_error;
                if (it->is_regular_file(type_error)) {
                    files.try_emplace(upper(it->path().filename().string()), it->path());
                }
            }
        }

        /// The face name of a WIN.INI [fonts] key: "MS Sans Serif 8,10,12 (VGA res)" -> "MS Sans Serif"
        [[nodiscard]] std::string face_of(std::string_view key) {
            std::size_t end = key.find('(');
            for (std::size_t i = 0; i < key.size(); ++i) {
                if (std::isdigit(static_cast<unsigned char>(key[i])) && (i == 0 || key[i - 1] == ' ')) {
                    end = std::min(end, i);
                    break;
                }
            }
            std::string_view face = key.substr(0, end);
            while (!face.empty() && face.back() == ' ') face.remove_suffix(1);
            return std::string(face);
        }
    }

    nkx::expected<installation, std::string> installation::open(const std::filesystem::path& dir) {
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec)) {
            return nkx::make_unexpected(dir.string() + " is not a directory");
        }
        installation inst;
        inst.m_dir = dir;
        index_directory(dir, inst.m_files);
        // Then SYSTEM, whatever its case: the WINDOWS directory's own files come first
        std::error_code sub;
        for (std::filesystem::directory_iterator it(dir, sub), end; !sub && it != end; it.increment(sub)) {
            std::error_code type_error;
            if (upper(it->path().filename().string()) == "SYSTEM" && it->is_directory(type_error)) {
                index_directory(it->path(), inst.m_files);
            }
        }
        for (const char* required : {"WIN.INI", "PROGMAN.EXE"}) {
            if (!inst.find(required)) {
                return nkx::make_unexpected(dir.string() + " doesn't look like a Windows 3.x directory (no " +
                                            required + ")");
            }
        }
        const auto load = [&](const char* name, ini_file& into) -> nkx::expected<void, std::string> {
            if (const auto path = inst.find(name)) {
                auto ini = ini_file::load(*path);
                if (!ini) {
                    return nkx::make_unexpected(ini.error());
                }
                into = std::move(*ini);
            }
            return {};
        };
        for (const auto& [name, ini] : {std::pair<const char*, ini_file*>{"WIN.INI", &inst.m_win_ini},
                                        {"SYSTEM.INI", &inst.m_system_ini}, {"PROGMAN.INI", &inst.m_progman_ini}}) {
            if (auto loaded = load(name, *ini); !loaded) {
                return nkx::make_unexpected(loaded.error());
            }
        }
        return inst;
    }

    std::optional<std::filesystem::path> installation::find(std::string_view name) const {
        if (const auto it = m_files.find(upper(name)); it != m_files.end()) {
            return it->second;
        }
        return std::nullopt;
    }

    std::optional<std::filesystem::path> installation::map_dos_path(std::string_view dos_path) const {
        const std::string path = upper(dos_path);
        const std::size_t slash = path.find_last_of("\\/:");
        const std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
        const std::string dir = slash == std::string::npos ? std::string{} : path.substr(0, slash);
        // A bare name, or one in a directory ending with WINDOWS or WINDOWS\SYSTEM: look in the installation
        const auto ends_with = [&](std::string_view suffix) {
            return dir.size() >= suffix.size() && dir.compare(dir.size() - suffix.size(), suffix.size(), suffix) == 0;
        };
        if (dir.empty() || ends_with("WINDOWS") || ends_with("WINDOWS\\SYSTEM") || ends_with("WINDOWS/SYSTEM")) {
            return find(name);
        }
        return std::nullopt;
    }

    std::vector<group_ref> installation::groups() const {
        std::vector<group_ref> listed;
        if (const auto* section = m_progman_ini.find("Groups")) {
            for (const auto& [key, value] : section->entries) {
                if (key.size() > 5 && equal_ignoring_case(key.substr(0, 5), "Group")) {
                    const int number = std::atoi(key.c_str() + 5);
                    if (const auto path = map_dos_path(value); number > 0 && path) {
                        listed.push_back({number, *path});
                    }
                }
            }
        }
        std::vector<group_ref> ordered;
        std::istringstream order(m_progman_ini.get("Settings", "Order").value_or(""));
        for (int number = 0; order >> number;) {
            const auto it = std::ranges::find(listed, number, &group_ref::number);
            if (it != listed.end()) {
                ordered.push_back(*it);
                listed.erase(it);
            }
        }
        ordered.insert(ordered.end(), listed.begin(), listed.end());
        return ordered;
    }

    nkx::expected<ne_module, std::string> installation::module(std::string_view name) const {
        const std::string key = upper(name);
        if (const auto it = m_modules.find(key); it != m_modules.end()) {
            return it->second;
        }
        const auto path = find(name);
        if (!path) {
            return nkx::make_unexpected("no " + key + " in " + m_dir.string());
        }
        auto module = ne_module::load(*path);
        if (!module) {
            return nkx::make_unexpected(module.error());
        }
        return m_modules.emplace(key, std::move(*module)).first->second;
    }

    nkx::expected<ne_module, std::string> installation::display_driver() const {
        std::string driver = m_system_ini.get("boot", "display.drv").value_or("VGA.DRV");
        return module(driver);
    }

    nkx::expected<font_location, std::string> installation::font(std::string_view face, int point_size) const {
        std::string wanted = m_win_ini.get("FontSubstitutes", face).value_or(std::string(face));
        std::optional<std::filesystem::path> file;
        if (equal_ignoring_case(wanted, "System")) {
            file = find(m_system_ini.get("boot", "fonts.fon").value_or("VGASYS.FON"));
        } else if (const auto* fonts = m_win_ini.find("fonts")) {
            for (const auto& [key, value] : fonts->entries) {
                if (equal_ignoring_case(face_of(key), wanted)) {
                    file = find(value);
                    break;
                }
            }
        }
        if (!file) {
            return nkx::make_unexpected("no font file for \"" + std::string(face) + "\"");
        }
        try {
            const onyx_font::container_info info = onyx_font::font_factory::analyze(*file);
            if (info.fonts.empty()) {
                return nkx::make_unexpected(file->filename().string() + " holds no fonts");
            }
            std::size_t best = 0;
            int best_distance = INT_MAX;
            for (std::size_t i = 0; i < info.fonts.size(); ++i) {
                const int distance = std::abs(static_cast<int>(info.fonts[i].point_size) - point_size);
                if (distance < best_distance) {
                    best = i;
                    best_distance = distance;
                }
            }
            const auto& f = info.fonts[best];
            return font_location{*file, best, f.name, f.point_size, f.pixel_height};
        } catch (const std::exception& e) {
            return nkx::make_unexpected(file->filename().string() + ": " + e.what());
        }
    }
}
